using System.IO;
using System.ComponentModel;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using Microsoft.Win32;
using Oryon.Core;

namespace Oryon.App;

public partial class Janela : Window
{
    private readonly DispatcherTimer _relogio = new() { Interval = TimeSpan.FromSeconds(1) };
    private readonly Lock _trava = new();
    private CancellationTokenSource? _parar;
    private readonly CameraVirtual _camera = new();
    private bool _cameraLigada, _saindo;
    private volatile bool _escondida = true;
    private bool _bloqueado;

    public event Action? FoiParaBandeja;

    /// <summary>Uma linha para quem não está com a janela aberta.</summary>
    public event Action<string>? Resumo;

    public bool CameraLigada => _cameraLigada;
    public bool PodeAlternarCamera => BotaoCamera.IsEnabled;

    private int _quedas, _segundos;
    private volatile Cliente? _cliente;
    private WriteableBitmap? _bitmap;

    // Só a imagem mais nova interessa: se a tela atrasar, as do meio somem
    private byte[] _pronta = [];
    private (int Largura, int Altura) _tamanho;
    private bool _agendada;

    public Janela()
    {
        InitializeComponent();
        _relogio.Tick += (_, _) =>
        {
            MostrarMedidas();
            if (_cameraLigada) MostrarCamera();
            Resumo?.Invoke($"Oryon: {Aviso.Text}\n{AvisoCamera.Text}");
        };
        _relogio.Start();
        IsVisibleChanged += (_, _) => VerSePrecisaDaPrevia();
        StateChanged += (_, _) => VerSePrecisaDaPrevia();
        SystemEvents.SessionSwitch += AoTrocarSessao;
        if (Preferencias.CameraLigada && CameraVirtual.Instalada) AlternarCamera();
        if (Configuracao.Ler() is { } c) Conectar(c.Codigo, c.Endereco);
        else Parear();
    }

    /// <summary>Minimizada ou com o PC bloqueado ninguém vê a prévia, e ela manteria a câmera do celular ligada.</summary>
    private void VerSePrecisaDaPrevia() => _escondida = !IsVisible || WindowState == WindowState.Minimized || _bloqueado;

    private void AoTrocarSessao(object sender, SessionSwitchEventArgs e) => Dispatcher.BeginInvoke(() =>
    {
        if (e.Reason == SessionSwitchReason.SessionLock) _bloqueado = true;
        else if (e.Reason == SessionSwitchReason.SessionUnlock) _bloqueado = false;
        VerSePrecisaDaPrevia();
    });

    private void AoClicar(object sender, RoutedEventArgs e)
    {
        if (_parar is not null) _parar.Cancel();
        else if (Configuracao.Ler() is { } c) Conectar(c.Codigo, c.Endereco);
        else Parear();
    }

    private void AoClicarParear(object sender, RoutedEventArgs e)
    {
        if (Pareamento.Visibility == Visibility.Visible) SairDoPareamento();
        else Parear();
    }

    /// <summary>Mostra um código novo em QR e espera o celular que o ler.</summary>
    private void Parear()
    {
        var codigo = Codigo.Gerar();
        using var dados = QRCoder.QRCodeGenerator.GenerateQrCode(Codigo.Qr(codigo), QRCoder.QRCodeGenerator.ECCLevel.M);
        var pontos = dados.ModuleMatrix;
        var bytes = new byte[pontos.Count * pontos.Count];
        for (var y = 0; y < pontos.Count; y++)
            for (var x = 0; x < pontos.Count; x++) bytes[y * pontos.Count + x] = pontos[y][x] ? (byte)0 : (byte)255;
        Qr.Source = BitmapSource.Create(pontos.Count, pontos.Count, 96, 96, PixelFormats.Gray8, null, bytes, pontos.Count);
        if (Configuracao.Ler() is { } c) Endereco.Text = c.Endereco;
        Pareamento.Visibility = Visibility.Visible;
        BotaoParear.Content = "_Cancelar";
        Conectar(codigo, null, pareando: true);
    }

    private void SairDoPareamento()
    {
        FecharPareamento();
        if (Configuracao.Ler() is { } c) Conectar(c.Codigo, c.Endereco); // volta ao celular de antes
        else _parar?.Cancel();
    }

    private void FecharPareamento()
    {
        Pareamento.Visibility = Visibility.Collapsed;
        Qr.Source = null;
        BotaoParear.Content = "_Parear celular";
    }

    private void AoClicarManual(object sender, RoutedEventArgs e)
    {
        var endereco = Endereco.Text.Trim();
        if (Uri.CheckHostName(endereco) != UriHostNameType.IPv4) Aviso.Text = "Digite o endereço que aparece no celular, como 192.168.0.10.";
        else if (Codigo.Segredo(CodigoTexto.Text) is null) Aviso.Text = "O código tem 16 letras e números. Confira no celular.";
        else
        {
            FecharPareamento();
            Conectar(CodigoTexto.Text, endereco);
        }
    }

    /// <summary>Troca a conexão atual por esta.</summary>
    private async void Conectar(string codigo, string? endereco, bool pareando = false)
    {
        if (Codigo.Segredo(codigo) is not { } segredo) return;
        _parar?.Cancel();
        using var parar = _parar = new CancellationTokenSource();
        var transporte = new TransporteLocal(segredo, endereco);
        var cliente = _cliente = new Cliente(transporte, segredo, emUso: () => !_escondida || _camera.EmUso);
        _quedas = _segundos = 0;
        var conectado = false;
        Situacao? ultima = null;
        cliente.Imagem += (d, f) => AoReceberImagem(cliente, d, f);
        cliente.MudouSituacao += s => Dispatcher.BeginInvoke(() =>
        {
            if (_cliente != cliente) return;
            if (pareando && s is Situacao.Conectando or Situacao.SemResposta) return; // ainda ninguém leu o QR
            Aviso.Text = Explicar(s);
            if (conectado && s == Situacao.SemResposta) _quedas++;
            conectado = s is Situacao.Conectado or Situacao.EmEspera;
            // Só a primeira tentativa: insistir a cada segundo encheria o registro
            if (s != Situacao.Conectando && s != ultima) Registro.Escrever(s.ToString());
            if (s != Situacao.Conectando) ultima = s;
            if (s != Situacao.Conectado) return;
            if (pareando) FecharPareamento();
            pareando = false;
            try { new Configuracao(transporte.Endereco!, codigo).Gravar(); }
            catch (Exception erro) when (erro is IOException or UnauthorizedAccessException) { Aviso.Text += " Não deu para guardar o pareamento."; }
        });
        Botao.Content = "Des_conectar";
        Botao.IsEnabled = !pareando;
        Aviso.Text = pareando ? "Esperando o celular ler o QR…" : "Conectando ao celular…";
        var texto = "Desconectado";
        try { texto = Explicar(await Task.Run(() => cliente.ExecutarAsync(parar.Token))); }
        catch (OperationCanceledException) { }
        catch (Exception erro) { texto = $"Erro inesperado: {erro.Message}"; }

        if (Sessao(cliente) is { Length: > 0 } resumo) Registro.Escrever("Fim. " + resumo);
        if (_cliente != cliente) return; // outra conexão tomou o lugar
        _parar = null;
        _cliente = null;
        Previa.Source = _bitmap = null;
        Medidas.Text = Sessao(cliente); // fica na tela para anotar
        Aviso.Text = texto;
        Botao.Content = "_Conectar";
        Botao.IsEnabled = true;
    }

    private void AoClicarCamera(object sender, RoutedEventArgs e) => AlternarCamera();

    public void Mostrar()
    {
        Show();
        if (WindowState == WindowState.Minimized) WindowState = WindowState.Normal;
        Activate();
    }

    public void Sair()
    {
        _saindo = true;
        Close();
    }

    public async void AlternarCamera()
    {
        if (!_cameraLigada && !CameraVirtual.Instalada)
        {
            AvisoCamera.Text = "A câmera não está instalada. Rode scripts\\instalar.ps1 como administrador.";
            return;
        }
        BotaoCamera.IsEnabled = false;
        AvisoCamera.Text = _cameraLigada ? "Desligando a câmera…" : "Ligando a câmera…";
        try
        {
            await Task.Run(_cameraLigada ? _camera.Desligar : _camera.Ligar);
            Preferencias.CameraLigada = _cameraLigada = !_cameraLigada;
            MostrarCamera();
        }
        catch (Exception erro) { AvisoCamera.Text = $"O Windows não ligou a câmera (0x{erro.HResult:X8})."; }
        BotaoCamera.Content = _cameraLigada ? "Des_ligar câmera" : "_Ligar câmera";
        BotaoCamera.IsEnabled = true;
    }

    private void MostrarCamera() => AvisoCamera.Text = !_cameraLigada ? "Câmera desligada"
        : _camera.EmUso ? "Câmera ligada, em uso por um app"
        : "Câmera ligada. No app, escolha \"Oryon Camera\".";

    private void AoReceberImagem(Cliente cliente, Decodificador d, Formato f)
    {
        if (_cliente != cliente) return;
        _camera.Publicar(d, f.Rotacao); // antes da prévia: é este vídeo que tem pressa
        if (_escondida) return; // ninguém está olhando a prévia
        lock (_trava)
        {
            var n = d.Largura * d.Altura * 4;
            if (_pronta.Length != n) _pronta = new byte[n];
            d.CopiarBgra(_pronta, f.Rotacao);
            _tamanho = f.Rotacao % 180 == 0 ? (d.Largura, d.Altura) : (d.Altura, d.Largura);
            if (_agendada) return;
            _agendada = true;
        }
        Dispatcher.BeginInvoke(DispatcherPriority.Render, Desenhar);
    }

    private void Desenhar()
    {
        lock (_trava)
        {
            _agendada = false;
            if (_cliente is null) return;
            var (l, a) = _tamanho;
            if (_bitmap is null || _bitmap.PixelWidth != l || _bitmap.PixelHeight != a)
                Previa.Source = _bitmap = new WriteableBitmap(l, a, 96, 96, PixelFormats.Bgr32, null);
            _bitmap.WritePixels(new Int32Rect(0, 0, l, a), _pronta, l * 4, 0);
        }
    }

    private void MostrarMedidas()
    {
        if (_cliente is null) return;
        var r = _cliente.Medidor.Ler(zerar: true);
        // Só o que ajuda a achar a hora de um problema, mais um resumo por minuto
        if (r.Perdidos > 0 || r.MaiorPausaMs > 500)
            Registro.Escrever($"perdidos {r.Perdidos}, pausa {r.MaiorPausaMs:F0} ms, p95 {r.P95Ms:F0} ms, rede {_cliente.Relogio.IdaEVoltaUs / 1000.0:F0} ms");
        if (r.Quadros > 0 && ++_segundos % 60 == 0) Registro.Escrever(Sessao(_cliente));
        Medidas.Text = (r.Quadros == 0
            ? "Sem vídeo"
            : $"{r.Fps:F0} fps   atraso {(_cliente.AtrasoIncompleto ? "acima de " : "")}{r.MedianaMs:F0} ms (p95 {r.P95Ms:F0} ms)   perdidos {r.Perdidos}   rede {_cliente.Relogio.IdaEVoltaUs / 1000.0:F0} ms") + "\n" + Sessao(_cliente);
    }

    private string Sessao(Cliente c)
    {
        var r = c.Sessao.Ler();
        return r.Quadros == 0 ? "" :
            $"Sessão {TimeSpan.FromSeconds(r.Segundos):hh\\:mm\\:ss}   média {r.Fps:F1} fps   atraso {r.MedianaMs:F0} ms (p95 {r.P95Ms:F0} ms)   perdidos {r.Perdidos}   maior pausa {r.MaiorPausaMs:F0} ms   quedas {_quedas}"
            + (r.ForaDoArSegundos >= 1 ? $" ({TimeSpan.FromSeconds(r.ForaDoArSegundos):hh\\:mm\\:ss} fora do ar)" : "");
    }

    private static string Explicar(Situacao s) => s switch
    {
        Situacao.Conectando => "Conectando ao celular…",
        Situacao.Conectado => "Conectado",
        Situacao.SemResposta => "Procurando o celular… Confira se o Oryon dele está iniciado e na mesma rede.",
        Situacao.CodigoErrado => "Este celular foi pareado com outro computador. Clique em Parear celular.",
        Situacao.Substituido => "Outro computador assumiu a transmissão.",
        Situacao.Parado => "A transmissão foi parada no celular. Esperando ela voltar…",
        Situacao.SemCamera => "O celular não conseguiu usar a câmera. Veja o aviso na tela dele.",
        Situacao.CameraOcupada => "Outro app está usando a câmera do celular. O vídeo volta sozinho quando ele soltar.",
        Situacao.EmEspera => "Conectado. A câmera do celular fica desligada até algum app usar a Oryon Camera.",
        Situacao.IdentidadeFalsa => "Quem respondeu não é o seu celular. A conexão foi recusada.",
        _ => "",
    };

    protected override void OnClosing(CancelEventArgs e)
    {
        if (!_saindo)
        {
            e.Cancel = true;
            Hide();
            FoiParaBandeja?.Invoke();
            return;
        }
        _parar?.Cancel();
        base.OnClosing(e);
    }

    protected override void OnClosed(EventArgs e)
    {
        SystemEvents.SessionSwitch -= AoTrocarSessao; // evento do sistema: seguraria a janela
        Task.Run(_camera.Dispose).Wait(TimeSpan.FromSeconds(5)); // retira a câmera; se travar, o Windows a retira no fim do processo
        base.OnClosed(e);
    }
}
