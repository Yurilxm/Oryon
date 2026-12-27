using System.IO;
using System.ComponentModel;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using Oryon.Core;

namespace Oryon.App;

public partial class Janela : Window
{
    private readonly DispatcherTimer _relogio = new() { Interval = TimeSpan.FromSeconds(1) };
    private readonly Lock _trava = new();
    private CancellationTokenSource? _parar;
    private Cliente? _cliente;
    private WriteableBitmap? _bitmap;

    // Só a imagem mais nova interessa: se a tela atrasar, as do meio somem
    private byte[] _pronta = [];
    private (int Largura, int Altura) _tamanho;
    private bool _agendada;

    public Janela()
    {
        InitializeComponent();
        if (Configuracao.Ler() is { } c) (Endereco.Text, CodigoTexto.Text) = (c.Endereco, c.Codigo);
        _relogio.Tick += (_, _) => MostrarMedidas();
    }

    private async void AoClicar(object sender, RoutedEventArgs e)
    {
        if (_parar is not null)
        {
            _parar.Cancel();
            return;
        }
        var endereco = Endereco.Text.Trim();
        if (Uri.CheckHostName(endereco) == UriHostNameType.Unknown)
        {
            Aviso.Text = "Digite o endereço que aparece no celular, como 192.168.0.10.";
            return;
        }
        if (Codigo.Segredo(CodigoTexto.Text) is not { } segredo)
        {
            Aviso.Text = "O código tem 16 letras e números. Confira no celular.";
            return;
        }

        using var parar = _parar = new CancellationTokenSource();
        var cliente = _cliente = new Cliente(new TransporteTls(endereco), segredo);
        var configuracao = new Configuracao(endereco, CodigoTexto.Text);
        cliente.Imagem += AoReceberImagem;
        cliente.MudouSituacao += s => Dispatcher.BeginInvoke(() =>
        {
            if (_cliente != cliente) return;
            Aviso.Text = Explicar(s);
            if (s != Situacao.Conectado) return;
            try { configuracao.Gravar(); }
            catch (Exception erro) when (erro is IOException or UnauthorizedAccessException) { Aviso.Text += " Não deu para guardar o código."; }
        });
        Botao.Content = "Desconectar";
        Endereco.IsEnabled = CodigoTexto.IsEnabled = false;
        _relogio.Start();
        var texto = "Desconectado";
        try { texto = Explicar(await Task.Run(() => cliente.ExecutarAsync(parar.Token))); }
        catch (OperationCanceledException) { }
        catch (Exception erro) { texto = $"Erro inesperado: {erro.Message}"; }

        _relogio.Stop();
        _parar = null;
        _cliente = null;
        Previa.Source = _bitmap = null;
        Medidas.Text = "";
        Aviso.Text = texto;
        Botao.Content = "Conectar";
        Endereco.IsEnabled = CodigoTexto.IsEnabled = true;
    }

    private void AoReceberImagem(Decodificador d, Formato f)
    {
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
        Medidas.Text = r.Quadros == 0
            ? "Sem vídeo"
            : $"{r.Fps:F0} fps   atraso {(_cliente.AtrasoIncompleto ? "acima de " : "")}{r.MedianaMs:F0} ms (p95 {r.P95Ms:F0} ms)   perdidos {r.Perdidos}   rede {_cliente.Relogio.IdaEVoltaUs / 1000.0:F0} ms";
    }

    private static string Explicar(Situacao s) => s switch
    {
        Situacao.Conectando => "Conectando ao celular…",
        Situacao.Conectado => "Conectado",
        Situacao.SemResposta => "O celular não respondeu. Tentando de novo… Confira se o Oryon está iniciado e na mesma rede.",
        Situacao.CodigoErrado => "Código errado. Confira o que aparece no celular.",
        Situacao.Substituido => "Outro computador assumiu a transmissão.",
        Situacao.Parado => "A transmissão foi parada no celular. Esperando ela voltar…",
        Situacao.SemCamera => "O celular não conseguiu usar a câmera. Veja o aviso na tela dele.",
        Situacao.IdentidadeFalsa => "Quem respondeu não é o seu celular. A conexão foi recusada.",
        _ => "",
    };

    protected override void OnClosing(CancelEventArgs e)
    {
        _parar?.Cancel();
        base.OnClosing(e);
    }
}
