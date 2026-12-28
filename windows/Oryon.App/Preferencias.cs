using Microsoft.Win32;

namespace Oryon.App;

/// <summary>Escolhas da pessoa, no registro do usuário. Nada aqui exige administrador.</summary>
internal static class Preferencias
{
    public const string NaBandeja = "--bandeja";
    private const string Chave = @"Software\Oryon", Inicio = @"Software\Microsoft\Windows\CurrentVersion\Run";

    private static string Comando => $"\"{Environment.ProcessPath}\" {NaBandeja}";

    /// <summary>A câmera estava ligada: ao abrir, liga de novo.</summary>
    public static bool CameraLigada { get => Ler(nameof(CameraLigada)); set => Gravar(nameof(CameraLigada), value); }

    public static bool AvisouBandeja { get => Ler(nameof(AvisouBandeja)); set => Gravar(nameof(AvisouBandeja), value); }

    public static bool ComWindows
    {
        get
        {
            using var k = Registry.CurrentUser.OpenSubKey(Inicio);
            return k?.GetValue("Oryon") as string == Comando; // outra cópia do programa não conta
        }
        set
        {
            using var k = Registry.CurrentUser.CreateSubKey(Inicio);
            if (value) k.SetValue("Oryon", Comando);
            else k.DeleteValue("Oryon", throwOnMissingValue: false);
        }
    }

    private static bool Ler(string nome)
    {
        using var k = Registry.CurrentUser.OpenSubKey(Chave);
        return k?.GetValue(nome) is 1;
    }

    private static void Gravar(string nome, bool valor)
    {
        using var k = Registry.CurrentUser.CreateSubKey(Chave);
        k.SetValue(nome, valor ? 1 : 0, RegistryValueKind.DWord);
    }
}
