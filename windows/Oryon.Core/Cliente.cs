using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Security.Authentication;
using System.Security.Cryptography;

namespace Oryon.Core;

public enum Situacao { Conectando, Conectado, SemResposta, CodigoErrado, Substituido, Parado, SemCamera, CameraOcupada, EmEspera, IdentidadeFalsa }

/// <summary>Conecta, prova o código, recebe e decodifica. Reconecta sozinho até ser cancelado.</summary>
/// <param name="emUso">alguém precisa do vídeo agora? Chamado de outra thread. Sem ele, o celular transmite sempre</param>
public sealed class Cliente(ITransporte transporte, byte[] segredo, Func<bool>? emUso = null)
{
    private readonly Uso? _uso = emUso is null ? null : new(emUso);

    // Da conexão atual. Celular antigo não conhece o USO e cairia: só vai para quem avisou que aceita
    private volatile bool _aceitaUso, _dispensado;

    private static readonly TimeSpan Silencio = TimeSpan.FromSeconds(5);
    private static readonly double[] Esperas = [0.3, 1];

    public Medidor Medidor { get; } = new();

    /// <summary>Desde o começo: quem mostra medidas zera o <see cref="Medidor"/>, e nunca este.</summary>
    public Medidor Sessao { get; } = new();
    public RelogioRemoto Relogio { get; } = new();

    /// <summary>A câmera não informou a hora da captura: o atraso real é maior que o medido.</summary>
    public bool AtrasoIncompleto { get; private set; }

    /// <summary>Chamados fora da tela, em ordem.</summary>
    public event Action<Situacao>? MudouSituacao;

    /// <summary>Imagem pronta. O decodificador só vale durante a chamada.</summary>
    public event Action<Decodificador, Formato>? Imagem;

    /// <returns>Por que parou, quando insistir não adianta.</returns>
    public async Task<Situacao> ExecutarAsync(CancellationToken parar)
    {
        for (var tentativa = 0; ;)
        {
            var antes = Sessao.Ler().Quadros;
            Situacao fim;
            try
            {
                MudouSituacao?.Invoke(Situacao.Conectando);
                fim = await UmaConexaoAsync(parar).ConfigureAwait(false);
            }
            catch (Exception e) when (!parar.IsCancellationRequested
                && e is IOException or SocketException or AuthenticationException or OperationCanceledException or ObjectDisposedException)
            {
                fim = Situacao.SemResposta;
            }
            parar.ThrowIfCancellationRequested();
            MudouSituacao?.Invoke(fim);
            // Substituído: outro PC assumiu; insistir faria os dois se derrubarem sem parar
            if (fim is Situacao.CodigoErrado or Situacao.Substituido or Situacao.IdentidadeFalsa) return fim;
            if (Sessao.Ler().Quadros != antes) tentativa = 0;
            await Task.Delay(TimeSpan.FromSeconds(Esperas[Math.Min(tentativa++, Esperas.Length - 1)]), parar).ConfigureAwait(false);
        }
    }

    private async Task<Situacao> UmaConexaoAsync(CancellationToken parar)
    {
        await using var conexao = await transporte.ConectarAsync(parar).ConfigureAwait(false);
        using var vida = CancellationTokenSource.CreateLinkedTokenSource(parar);

        var ola = await ComPrazoAsync(conexao, vida.Token).ConfigureAwait(false);
        Protocolo.Exigir(ola.Tipo == Tipo.Ola && ola.Dados.Length == 33 && ola.Dados[0] == Protocolo.Versao);
        var autenticacao = new Autenticacao(segredo, conexao.ResumoDoCertificado);
        var dele = ola.Dados[1..];
        var meu = RandomNumberGenerator.GetBytes(32);
        await conexao.EnviarAsync(Protocolo.Montar(Tipo.ProvaPc, [.. meu, .. autenticacao.ProvaDoPc(dele, meu)]), vida.Token).ConfigureAwait(false);
        var resposta = await ComPrazoAsync(conexao, vida.Token).ConfigureAwait(false);
        if (resposta.Tipo == Tipo.Fim) return Traduzir(resposta.Dados);
        if (resposta.Tipo != Tipo.ProvaCelular
            || !CryptographicOperations.FixedTimeEquals(resposta.Dados, autenticacao.ProvaDoCelular(dele, meu)))
            return Situacao.IdentidadeFalsa;

        _aceitaUso = _dispensado = false;
        Medidor.NovaConexao();
        Sessao.NovaConexao();
        MudouSituacao?.Invoke(Situacao.Conectado);
        var envios = Task.WhenAll(PingarAsync(conexao, vida.Token), AvisarUsoAsync(conexao, vida.Token));
        try
        {
            return await ReceberAsync(conexao, vida.Token).ConfigureAwait(false);
        }
        finally
        {
            await vida.CancelAsync().ConfigureAwait(false);
            await envios.ConfigureAwait(false);
        }
    }

    private async Task<Situacao> ReceberAsync(IConexao conexao, CancellationToken parar)
    {
        Decodificador? decodificador = null;
        Formato? formato = null;
        var esperandoChave = true;
        Situacao? pausa = null;
        try
        {
            while (true)
            {
                var m = await ComPrazoAsync(conexao, parar).ConfigureAwait(false);
                switch (m.Tipo)
                {
                    case Tipo.Pong:
                        Relogio.Registrar(Protocolo.LerPong(m.Dados), Core.Relogio.AgoraUs);
                        break;
                    case Tipo.Config:
                        formato = Protocolo.LerConfig(m.Dados);
                        break;
                    case Tipo.Fim:
                        return Traduzir(m.Dados);
                    case Tipo.Pausa:
                        var motivo = _dispensado ? Situacao.EmEspera : Situacao.CameraOcupada;
                        if (pausa != motivo) MudouSituacao?.Invoke(motivo);
                        pausa = motivo;
                        break;
                    case Tipo.Quadro:
                        var q = Protocolo.LerQuadro(m.Dados);
                        AtrasoIncompleto = q.Estimada;
                        _aceitaUso = q.AceitaUso;
                        if (pausa is not null && _dispensado) // sobra que cruzou com a pausa: o vídeo não voltou
                        {
                            esperandoChave = true;
                            break;
                        }
                        if (esperandoChave && !q.Chave) break;
                        // Chave pode ser outra câmera, com outro tamanho: o decodificador se adapta
                        esperandoChave = false;
                        if (pausa is not null)
                        {
                            pausa = null;
                            Medidor.Pausa();
                            Sessao.Pausa();
                            MudouSituacao?.Invoke(Situacao.Conectado);
                        }
                        int prontas;
                        try
                        {
                            decodificador ??= new Decodificador();
                            prontas = decodificador.Decodificar(q.Dados.Span, q.CapturaUs * 10);
                        }
                        catch (COMException)
                        {
                            decodificador?.Dispose();
                            decodificador = null;
                            esperandoChave = true;
                            await conexao.EnviarAsync(Protocolo.Montar(Tipo.PedirChave), parar).ConfigureAwait(false);
                            break;
                        }
                        if (prontas == 0) break;
                        // Quadro pode chegar antes do CONFIG: mostra deitado até ele vir
                        Imagem?.Invoke(decodificador, formato ?? new(decodificador.Largura, decodificador.Altura, 30, 0, false));
                        var agora = Core.Relogio.AgoraUs;
                        long? atraso = Relogio.Pronto ? agora - Relogio.ParaPc(q.CapturaUs) : null;
                        Medidor.Quadro(q.Numero, atraso, agora);
                        Sessao.Quadro(q.Numero, atraso, agora);
                        break;
                    default:
                        throw new InvalidDataException($"Mensagem inesperada: {m.Tipo}");
                }
            }
        }
        finally
        {
            decodificador?.Dispose();
        }
    }

    /// <summary>O PONG de cada segundo garante movimento: silêncio longo é conexão morta.</summary>
    private static async Task<Mensagem> ComPrazoAsync(IConexao conexao, CancellationToken parar)
    {
        using var prazo = CancellationTokenSource.CreateLinkedTokenSource(parar);
        prazo.CancelAfter(Silencio);
        return await conexao.ReceberAsync(prazo.Token).ConfigureAwait(false);
    }

    private static async Task PingarAsync(IConexao conexao, CancellationToken parar)
    {
        try
        {
            for (var i = 0; ; i++)
            {
                await conexao.EnviarAsync(Protocolo.Ping(Core.Relogio.AgoraUs), parar).ConfigureAwait(false);
                await Task.Delay(i < 5 ? 100 : 1000, parar).ConfigureAwait(false); // começa rápido para medir logo
            }
        }
        catch (Exception e) when (e is OperationCanceledException or IOException or ObjectDisposedException)
        {
            // quem recebe percebe a queda e decide
        }
    }

    /// <summary>Sem ninguém usando a câmera, o celular a desliga: é ela que gasta a bateria dele.</summary>
    private async Task AvisarUsoAsync(IConexao conexao, CancellationToken parar)
    {
        if (_uso is null) return;
        try
        {
            while (true)
            {
                var precisa = _uso.Precisa(Core.Relogio.AgoraUs);
                if (_aceitaUso && precisa == _dispensado)
                {
                    _dispensado = !precisa; // antes de enviar: a resposta pode chegar primeiro
                    await conexao.EnviarAsync(Protocolo.Uso(precisa), parar).ConfigureAwait(false);
                }
                await Task.Delay(250, parar).ConfigureAwait(false);
            }
        }
        catch (Exception e) when (e is OperationCanceledException or IOException or ObjectDisposedException)
        {
            // quem recebe percebe a queda e decide
        }
    }

    private static Situacao Traduzir(byte[] dados) => dados.Length == 1 ? (MotivoFim)dados[0] switch
    {
        MotivoFim.CodigoErrado => Situacao.CodigoErrado,
        MotivoFim.Substituido => Situacao.Substituido,
        MotivoFim.Parado => Situacao.Parado,
        MotivoFim.SemCamera => Situacao.SemCamera,
        _ => Situacao.SemResposta,
    } : Situacao.SemResposta;
}
