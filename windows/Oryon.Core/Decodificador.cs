using System.Runtime.InteropServices;

namespace Oryon.Core;

/// <summary>H.264 pelo decodificador do Windows. Use de uma thread por vez.</summary>
public sealed unsafe partial class Decodificador : IDisposable
{
    [StructLayout(LayoutKind.Sequential)]
    private struct ImagemNativa { public long Tempo; public int Largura; public int Altura; }

    [LibraryImport("OryonNativo")] private static partial int OryonCriar(out nint d);
    [LibraryImport("OryonNativo")] private static partial void OryonDestruir(nint d);
    [LibraryImport("OryonNativo")] private static partial int OryonEnviar(nint d, byte* dados, int n, long tempo);
    [LibraryImport("OryonNativo")] private static partial int OryonReceber(nint d, out ImagemNativa imagem);
    [LibraryImport("OryonNativo")] private static partial int OryonBgra(nint d, byte* destino, int tamanho, int rotacao);

    private nint _d;

    internal nint Ponteiro => _d;

    public int Largura { get; private set; }
    public int Altura { get; private set; }

    public Decodificador() => Marshal.ThrowExceptionForHR(OryonCriar(out _d));

    /// <summary>Entrega um quadro e recolhe as imagens prontas.</summary>
    /// <returns>Quantas imagens saíram; a última fica disponível em <see cref="CopiarBgra"/>.</returns>
    public int Decodificar(ReadOnlySpan<byte> h264, long tempo)
    {
        ObjectDisposedException.ThrowIf(_d == 0, this);
        fixed (byte* p = h264) Marshal.ThrowExceptionForHR(OryonEnviar(_d, p, h264.Length, tempo));
        for (var n = 0; ; n++)
        {
            var hr = OryonReceber(_d, out var imagem);
            Marshal.ThrowExceptionForHR(hr);
            if (hr != 0) return n; // S_FALSE: quer mais dados
            (Largura, Altura) = (imagem.Largura, imagem.Altura);
        }
    }

    public void CopiarBgra(Span<byte> destino, int rotacao)
    {
        ObjectDisposedException.ThrowIf(_d == 0, this);
        fixed (byte* p = destino) Marshal.ThrowExceptionForHR(OryonBgra(_d, p, destino.Length, rotacao));
    }

    public void Dispose()
    {
        if (_d != 0) OryonDestruir(_d);
        _d = 0;
        GC.SuppressFinalize(this);
    }

    ~Decodificador() => Dispose();
}
