using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace Oryon.Core;

/// <summary>Último celular usado. O código fica cifrado para este usuário do Windows.</summary>
public sealed record Configuracao(string Endereco, string Codigo)
{
    private sealed record Arquivo(string Endereco, string CodigoCifrado);

    private static string Caminho => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Oryon", "celular.json");

    public static Configuracao? Ler()
    {
        try
        {
            var a = JsonSerializer.Deserialize<Arquivo>(File.ReadAllText(Caminho));
            if (a is null) return null;
            var codigo = ProtectedData.Unprotect(Convert.FromBase64String(a.CodigoCifrado), null, DataProtectionScope.CurrentUser);
            return new(a.Endereco, Encoding.UTF8.GetString(codigo));
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException or FormatException or CryptographicException)
        {
            return null; // sem arquivo ou ilegível: a pessoa digita de novo
        }
    }

    public void Gravar()
    {
        Directory.CreateDirectory(Path.GetDirectoryName(Caminho)!);
        var cifrado = ProtectedData.Protect(Encoding.UTF8.GetBytes(Codigo), null, DataProtectionScope.CurrentUser);
        File.WriteAllText(Caminho, JsonSerializer.Serialize(new Arquivo(Endereco, Convert.ToBase64String(cifrado))));
    }
}
