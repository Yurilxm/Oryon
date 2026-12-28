using System.Security.Cryptography;
using System.Text;

namespace Oryon.Core;

/// <summary>Código de pareamento: 80 bits em Base32, 16 letras.</summary>
public static class Codigo
{
    private const string Letras = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";

    public static string Gerar() => System.Security.Cryptography.RandomNumberGenerator.GetString(Letras, 16);

    /// <summary>O que o QR de pareamento leva.</summary>
    public static string Qr(string codigo) => "oryon:1:" + codigo;

    /// <returns>O segredo, ou null se o texto não é um código válido.</returns>
    public static byte[]? Segredo(string texto)
    {
        // 0, 1 e 8 não existem no código: quem digitou quis dizer a letra parecida
        var limpo = texto.Where(c => !char.IsWhiteSpace(c) && c != '-').Select(char.ToUpperInvariant)
            .Select(c => c switch { '0' => 'O', '1' => 'I', '8' => 'B', _ => c }).ToArray();
        if (limpo.Length != 16) return null;
        var saida = new byte[10];
        int acumulado = 0, bits = 0, i = 0;
        foreach (var letra in limpo)
        {
            var valor = Letras.IndexOf(letra);
            if (valor < 0) return null;
            acumulado = (acumulado << 5 | valor) & 0xFFF;
            bits += 5;
            if (bits < 8) continue;
            bits -= 8;
            saida[i++] = (byte)(acumulado >> bits);
        }
        return saida;
    }
}

/// <summary>Prova de que o outro lado sabe o código, presa ao certificado que ele está vendo.</summary>
public sealed class Autenticacao(byte[] segredo, byte[] resumoDoCertificado)
{
    public byte[] ProvaDoPc(byte[] numeroCelular, byte[] numeroPc) => Prova("oryon-1-pc", numeroCelular, numeroPc);
    public byte[] ProvaDoCelular(byte[] numeroCelular, byte[] numeroPc) => Prova("oryon-1-celular", numeroCelular, numeroPc);

    private byte[] Prova(string rotulo, byte[] a, byte[] b)
    {
        byte[] tudo = [.. Encoding.ASCII.GetBytes(rotulo), .. resumoDoCertificado, .. a, .. b];
        return HMACSHA256.HashData(segredo, tudo);
    }
}
