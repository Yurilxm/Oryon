using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Security.Cryptography;

namespace Oryon.Core;

/// <summary>
/// Acha o celular pareado perguntando direto a cada endereço da rede de casa. mDNS não serve: muitos roteadores não
/// repassam multicast entre o Wi-Fi e o cabo. Só responde quem tem o mesmo código.
/// </summary>
public static class Procura
{
    private const int TamanhoNumero = 16, TamanhoProva = 16, MaximoDeEnderecos = 1024;

    public static byte[] Pergunta(byte[] segredo, byte[] numero) =>
        [.. "ORYP"u8, Protocolo.Versao, .. numero, .. Prova(segredo, "oryon-1-procura"u8, numero)];

    public static byte[] Resposta(byte[] segredo, byte[] numero) =>
        [.. "ORYR"u8, Protocolo.Versao, .. Prova(segredo, "oryon-1-achado"u8, numero)];

    private static byte[] Prova(byte[] segredo, ReadOnlySpan<byte> rotulo, byte[] numero) =>
        HMACSHA256.HashData(segredo, (byte[])[.. rotulo, .. numero])[..TamanhoProva];

    /// <returns>O endereço do celular, ou null se ninguém respondeu.</returns>
    public static async Task<IPAddress?> AcharAsync(byte[] segredo, IReadOnlyCollection<IPAddress> enderecos, TimeSpan prazo,
        CancellationToken parar, int porta = Protocolo.Porta)
    {
        if (enderecos.Count == 0) return null;
        var numero = RandomNumberGenerator.GetBytes(TamanhoNumero);
        var (pergunta, esperada) = (Pergunta(segredo, numero), Resposta(segredo, numero));
        using var socket = new Socket(AddressFamily.InterNetwork, SocketType.Dgram, ProtocolType.Udp);
        socket.Bind(new IPEndPoint(IPAddress.Any, 0));
        // Sem isto, um endereço que recusa a porta faz a próxima leitura falhar no Windows
        const int semAvisoDeRecusa = -1744830452; // SIO_UDP_CONNRESET
        socket.IOControl(semAvisoDeRecusa, [0, 0, 0, 0], null);
        using var fim = CancellationTokenSource.CreateLinkedTokenSource(parar);
        fim.CancelAfter(prazo);
        var envio = EnviarAsync();
        try
        {
            var dados = new byte[64];
            while (true)
            {
                var r = await socket.ReceiveFromAsync(dados, SocketFlags.None, new IPEndPoint(IPAddress.Any, 0), fim.Token).ConfigureAwait(false);
                if (CryptographicOperations.FixedTimeEquals(dados.AsSpan(0, r.ReceivedBytes), esperada)) return ((IPEndPoint)r.RemoteEndPoint).Address;
            }
        }
        catch (OperationCanceledException) when (!parar.IsCancellationRequested) { return null; }
        catch (SocketException) { return null; }
        finally
        {
            await fim.CancelAsync().ConfigureAwait(false);
            await envio.ConfigureAwait(false);
        }

        async Task EnviarAsync()
        {
            try
            {
                for (var vez = 0; vez < 2; vez++) // UDP pode se perder
                {
                    var n = 0;
                    foreach (var e in enderecos)
                    {
                        try { await socket.SendToAsync(pergunta, SocketFlags.None, new IPEndPoint(e, porta), fim.Token).ConfigureAwait(false); }
                        catch (SocketException) { } // endereço sem caminho
                        if (++n % 64 == 0) await Task.Delay(5, fim.Token).ConfigureAwait(false);
                    }
                    await Task.Delay(prazo / 3, fim.Token).ConfigureAwait(false);
                }
            }
            catch (OperationCanceledException) { }
        }
    }

    /// <summary>Os endereços da rede de casa: só placas com roteador, o que deixa de fora VPNs como Tailscale e Radmin.</summary>
    public static List<IPAddress> Vizinhos()
    {
        var todos = new List<IPAddress>();
        foreach (var placa in NetworkInterface.GetAllNetworkInterfaces())
        {
            if (placa.OperationalStatus != OperationalStatus.Up
                || placa.NetworkInterfaceType is not (NetworkInterfaceType.Ethernet or NetworkInterfaceType.Wireless80211)) continue;
            var ip = placa.GetIPProperties();
            if (!ip.GatewayAddresses.Any(g => g.Address.AddressFamily == AddressFamily.InterNetwork && !g.Address.Equals(IPAddress.Any))) continue;
            foreach (var u in ip.UnicastAddresses.Where(u => u.Address.AddressFamily == AddressFamily.InterNetwork))
                todos.AddRange(Faixa(u.Address, u.PrefixLength));
        }
        return todos;
    }

    /// <summary>Todos os endereços da mesma rede, menos o próprio. Rede grande demais: só os 254 mais próximos.</summary>
    public static IEnumerable<IPAddress> Faixa(IPAddress meu, int prefixo)
    {
        if (prefixo is < 8 or > 30 || !Particular(meu)) yield break;
        if (1L << (32 - prefixo) > MaximoDeEnderecos) prefixo = 24;
        var eu = (uint)IPAddress.HostToNetworkOrder(BitConverter.ToInt32(meu.GetAddressBytes()));
        var mascara = uint.MaxValue << (32 - prefixo);
        for (var a = (eu & mascara) + 1; a < (eu | ~mascara); a++)
            if (a != eu) yield return new IPAddress(BitConverter.GetBytes(IPAddress.NetworkToHostOrder((int)a)));
    }

    private static bool Particular(IPAddress e) => e.GetAddressBytes() is var b
        && (b[0] == 10 || (b[0] == 172 && b[1] is >= 16 and < 32) || (b[0] == 192 && b[1] == 168));
}

/// <summary>Chega ao celular pelo último endereço e, se ele mudou, procura na rede.</summary>
public sealed class TransporteLocal(byte[] segredo, string? ultimo, int porta = Protocolo.Porta, Func<IReadOnlyCollection<IPAddress>>? vizinhos = null) : ITransporte
{
    private static readonly TimeSpan Descanso = TimeSpan.FromSeconds(8);
    private int _falhas;
    private DateTime _ultimaProcura;

    /// <summary>Onde o celular foi achado da última vez.</summary>
    public string? Endereco { get; private set; } = ultimo;

    public async Task<IConexao> ConectarAsync(CancellationToken parar)
    {
        var achado = await LocalizarAsync(parar).ConfigureAwait(false);
        // Endereço digitado sem resposta à procura: tenta assim mesmo
        var destino = achado?.ToString() ?? Endereco ?? throw new IOException("Celular não encontrado na rede");
        try
        {
            var conexao = await new TransporteTls(destino, porta).ConectarAsync(parar).ConfigureAwait(false);
            (Endereco, _falhas) = (destino, 0);
            return conexao;
        }
        catch
        {
            _falhas++;
            throw;
        }
    }

    private async Task<IPAddress?> LocalizarAsync(CancellationToken parar)
    {
        if (IPAddress.TryParse(Endereco, out var conhecido)
            && await Procura.AcharAsync(segredo, [conhecido], TimeSpan.FromMilliseconds(500), parar, porta).ConfigureAwait(false) is { } mesmo) return mesmo;
        // Com o celular fora de casa, não fica varrendo a rede sem parar
        if (_falhas > 3 && DateTime.UtcNow - _ultimaProcura < Descanso) return null;
        _ultimaProcura = DateTime.UtcNow;
        var achado = await Procura.AcharAsync(segredo, (vizinhos ?? Procura.Vizinhos)(), TimeSpan.FromSeconds(1.5), parar, porta).ConfigureAwait(false);
        if (achado is null) _falhas++;
        return achado;
    }
}
