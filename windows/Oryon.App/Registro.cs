using System.IO;

namespace Oryon.App;

/// <summary>Anota a hora de quedas e perdas em %LOCALAPPDATA%\Oryon\sessao.log. Sem endereço nem código.</summary>
internal static class Registro
{
    private const long Limite = 1_000_000;
    private static readonly string Arquivo =
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Oryon", "sessao.log");

    public static void Escrever(string texto)
    {
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(Arquivo)!);
            if (new FileInfo(Arquivo) is { Exists: true, Length: > Limite }) File.Move(Arquivo, Arquivo + ".anterior", overwrite: true);
            File.AppendAllText(Arquivo, $"{DateTime.Now:yyyy-MM-dd HH:mm:ss} {texto}{Environment.NewLine}");
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { } // o registro não pode atrapalhar o vídeo
    }
}
