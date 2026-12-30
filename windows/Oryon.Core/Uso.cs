namespace Oryon.Core;

/// <summary>Decide se o celular precisa mandar vídeo. Liga na hora e desliga com folga: apps fecham e reabrem a câmera em seguida.</summary>
public sealed class Uso(Func<bool> emUso)
{
    public const long FolgaUs = 30_000_000;
    private long? _ultimo;

    public bool Precisa(long agoraUs)
    {
        if (emUso()) _ultimo = agoraUs;
        return _ultimo is { } u && agoraUs - u < FolgaUs; // nunca usada: nem começa a contar
    }
}
