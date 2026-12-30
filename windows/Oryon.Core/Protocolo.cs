using System.Buffers.Binary;

namespace Oryon.Core;

public enum Tipo : byte
{
    Ola = 1, ProvaCelular = 2, Config = 3, Quadro = 4, Pong = 5, Fim = 6, Pausa = 7,
    ProvaPc = 64, Ping = 65, PedirChave = 66, Uso = 67,
}

public enum MotivoFim : byte { CodigoErrado = 1, Substituido = 2, Parado = 3, SemCamera = 4 }

public readonly record struct Mensagem(Tipo Tipo, byte[] Dados);

public readonly record struct Formato(int Largura, int Altura, int Fps, int Rotacao, bool Frontal);

public readonly record struct QuadroH264(uint Numero, bool Chave, bool Estimada, bool AceitaUso, long CapturaUs, long EnvioUs, ReadOnlyMemory<byte> Dados);

public readonly record struct Pong(long T0, long Chegada, long Saida);

/// <summary>Formato das mensagens. A descrição completa está em protocolo/README.md.</summary>
public static class Protocolo
{
    public const int Versao = 1;
    public const int Porta = 47800;
    public const int MaximoDoCelular = 4 * 1024 * 1024;

    public static async ValueTask<Mensagem> LerAsync(Stream entrada, CancellationToken parar)
    {
        var cabecalho = new byte[5];
        await entrada.ReadExactlyAsync(cabecalho, parar).ConfigureAwait(false);
        var tamanho = BinaryPrimitives.ReadUInt32BigEndian(cabecalho.AsSpan(1));
        if (tamanho > MaximoDoCelular) throw new InvalidDataException($"Mensagem com tamanho inválido: {tamanho}");
        var dados = new byte[tamanho];
        await entrada.ReadExactlyAsync(dados, parar).ConfigureAwait(false);
        return new((Tipo)cabecalho[0], dados);
    }

    public static byte[] Montar(Tipo tipo, ReadOnlySpan<byte> dados = default)
    {
        var tudo = new byte[5 + dados.Length];
        tudo[0] = (byte)tipo;
        BinaryPrimitives.WriteInt32BigEndian(tudo.AsSpan(1), dados.Length);
        dados.CopyTo(tudo.AsSpan(5));
        return tudo;
    }

    public static byte[] Ping(long t0)
    {
        Span<byte> d = stackalloc byte[8];
        BinaryPrimitives.WriteInt64BigEndian(d, t0);
        return Montar(Tipo.Ping, d);
    }

    public static byte[] Uso(bool precisa) => Montar(Tipo.Uso, [precisa ? (byte)1 : (byte)0]);

    public static Formato LerConfig(ReadOnlySpan<byte> d)
    {
        Exigir(d.Length == 8);
        var f = new Formato(BinaryPrimitives.ReadUInt16BigEndian(d), BinaryPrimitives.ReadUInt16BigEndian(d[2..]), d[4],
            BinaryPrimitives.ReadUInt16BigEndian(d[5..]), d[7] != 0);
        Exigir(f.Rotacao is 0 or 90 or 180 or 270);
        return f;
    }

    public static QuadroH264 LerQuadro(byte[] d)
    {
        Exigir(d.Length > 21);
        return new(BinaryPrimitives.ReadUInt32BigEndian(d), (d[4] & 1) != 0, (d[4] & 2) != 0, (d[4] & 4) != 0, BinaryPrimitives.ReadInt64BigEndian(d.AsSpan(5)),
            BinaryPrimitives.ReadInt64BigEndian(d.AsSpan(13)), d.AsMemory(21));
    }

    public static Pong LerPong(ReadOnlySpan<byte> d)
    {
        Exigir(d.Length == 24);
        return new(BinaryPrimitives.ReadInt64BigEndian(d), BinaryPrimitives.ReadInt64BigEndian(d[8..]),
            BinaryPrimitives.ReadInt64BigEndian(d[16..]));
    }

    internal static void Exigir(bool certo)
    {
        if (!certo) throw new InvalidDataException("Mensagem fora do formato");
    }
}
