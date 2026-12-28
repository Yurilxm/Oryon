using System.Net.Security;
using System.Net.Sockets;
using System.Security.Authentication;
using System.Security.Cryptography;

namespace Oryon.Core;

/// <summary>Caminho até o celular. Trocar TLS/TCP por outro (WebRTC, por exemplo) é trocar só isto.</summary>
public interface ITransporte
{
    Task<IConexao> ConectarAsync(CancellationToken parar);
}

/// <summary>Recebe por um lado só; o envio pode ser feito por qualquer thread.</summary>
public interface IConexao : IAsyncDisposable
{
    byte[] ResumoDoCertificado { get; }
    ValueTask<Mensagem> ReceberAsync(CancellationToken parar);
    Task EnviarAsync(byte[] mensagem, CancellationToken parar);
}

public sealed class TransporteTls(string endereco, int porta = Protocolo.Porta) : ITransporte
{
    public async Task<IConexao> ConectarAsync(CancellationToken parar)
    {
        using var prazo = CancellationTokenSource.CreateLinkedTokenSource(parar);
        prazo.CancelAfter(TimeSpan.FromSeconds(3)); // rede de casa: mais que isso é celular ausente
        var tcp = new TcpClient { NoDelay = true };
        try
        {
            await tcp.ConnectAsync(endereco, porta, prazo.Token).ConfigureAwait(false);
            var tls = new SslStream(tcp.GetStream());
            await tls.AuthenticateAsClientAsync(new SslClientAuthenticationOptions
            {
                TargetHost = "oryon",
                EnabledSslProtocols = SslProtocols.Tls13,
                // Certificado autoassinado: quem garante a identidade é a prova do código, presa a ele
                RemoteCertificateValidationCallback = (_, certificado, _, _) => certificado is not null,
            }, prazo.Token).ConfigureAwait(false);
            return new Conexao(tcp, tls, tls.RemoteCertificate!.GetCertHash(HashAlgorithmName.SHA256));
        }
        catch (OperationCanceledException) when (!parar.IsCancellationRequested)
        {
            tcp.Dispose();
            throw new IOException("O celular não respondeu");
        }
        catch
        {
            tcp.Dispose();
            throw;
        }
    }

    private sealed class Conexao(TcpClient tcp, SslStream tls, byte[] resumo) : IConexao
    {
        private readonly BufferedStream _entrada = new(tls, 64 * 1024);
        private readonly SemaphoreSlim _escrita = new(1);

        public byte[] ResumoDoCertificado => resumo;

        public ValueTask<Mensagem> ReceberAsync(CancellationToken parar) => Protocolo.LerAsync(_entrada, parar);

        public async Task EnviarAsync(byte[] mensagem, CancellationToken parar)
        {
            await _escrita.WaitAsync(parar).ConfigureAwait(false);
            try { await tls.WriteAsync(mensagem, parar).ConfigureAwait(false); }
            finally { _escrita.Release(); }
        }

        public ValueTask DisposeAsync()
        {
            tcp.Dispose(); // direto no TCP: a despedida do TLS esperaria uma rede que caiu
            return ValueTask.CompletedTask;
        }
    }
}
