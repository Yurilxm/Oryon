using Oryon.Core;
using Xunit;

namespace Oryon.Testes;

public class UnidadeTestes
{
    private static readonly Dictionary<string, string> Vetores = File.ReadAllLines("vetores.txt")
        .Where(l => l.Contains('=')).Select(l => l.Split('=', 2)).ToDictionary(p => p[0], p => p[1]);

    private static byte[] Hex(string nome) => Convert.FromHexString(Vetores[nome]);

    [Fact]
    public void Autenticacao_confere_com_os_vetores_do_celular()
    {
        var segredo = Codigo.Segredo(Vetores["codigo"])!;
        Assert.Equal(Hex("segredo"), segredo);
        var a = new Autenticacao(segredo, Hex("certificado"));
        Assert.Equal(Hex("provaPc"), a.ProvaDoPc(Hex("numeroCelular"), Hex("numeroPc")));
        Assert.Equal(Hex("provaCelular"), a.ProvaDoCelular(Hex("numeroCelular"), Hex("numeroPc")));
        Assert.Equal(Hex("mensagemPing"), Protocolo.Ping(long.Parse(Vetores["ping"])));
        Assert.Equal(Hex("mensagemSemUso"), Protocolo.Uso(false));
        Assert.Equal(Hex("mensagemEmUso"), Protocolo.Uso(true));
    }

    [Fact]
    public void Procura_e_qr_conferem_com_os_vetores_do_celular()
    {
        var segredo = Codigo.Segredo(Vetores["codigo"])!;
        Assert.Equal(Hex("procuraPergunta"), Procura.Pergunta(segredo, Hex("procuraNumero")));
        Assert.Equal(Hex("procuraResposta"), Procura.Resposta(segredo, Hex("procuraNumero")));
        Assert.Equal(Vetores["qr"], Codigo.Qr(Vetores["codigo"]));
        Assert.NotNull(Codigo.Segredo(Codigo.Gerar()));
        Assert.NotEqual(Codigo.Gerar(), Codigo.Gerar());
    }

    [Fact]
    public void Procura_fica_na_rede_de_casa()
    {
        var casa = Procura.Faixa(System.Net.IPAddress.Parse("192.168.0.20"), 24).Select(e => e.ToString()).ToList();
        Assert.Equal(253, casa.Count);
        Assert.Equal(("192.168.0.1", "192.168.0.254"), (casa[0], casa[^1]));
        Assert.DoesNotContain("192.168.0.20", casa);
        Assert.Equal(253, Procura.Faixa(System.Net.IPAddress.Parse("10.1.2.3"), 8).Count()); // rede enorme: só os próximos
        Assert.Empty(Procura.Faixa(System.Net.IPAddress.Parse("100.64.0.9"), 10)); // VPN
        Assert.Empty(Procura.Faixa(System.Net.IPAddress.Parse("8.8.8.8"), 24)); // internet
    }

    [Fact]
    public void Codigo_aceita_espacos_minusculas_e_letras_parecidas()
    {
        Assert.Equal(Codigo.Segredo("OIBAOIBAOIBAOIBA"), Codigo.Segredo("018a 018a-018a 018a"));
        Assert.Null(Codigo.Segredo("ABC"));
        Assert.Null(Codigo.Segredo("ABCDEFGHIJKLMNO9"));
    }

    [Fact]
    public async Task Tamanho_absurdo_e_mensagem_cortada_sao_recusados()
    {
        await Assert.ThrowsAsync<InvalidDataException>(async () => await Protocolo.LerAsync(new MemoryStream([4, 0xFF, 0xFF, 0xFF, 0xFF]), default));
        await Assert.ThrowsAsync<EndOfStreamException>(async () => await Protocolo.LerAsync(new MemoryStream([4, 0, 0, 0, 9, 1]), default));
        Assert.Throws<InvalidDataException>(() => Protocolo.LerQuadro(new byte[21]));
        Assert.Throws<InvalidDataException>(() => Protocolo.LerPong(new byte[23]));
        Assert.Throws<InvalidDataException>(() => Protocolo.LerConfig([5, 0, 2, 208, 30, 0, 45, 0])); // 45 graus
        Assert.Equal(new Formato(1280, 720, 30, 270, true), Protocolo.LerConfig([5, 0, 2, 208, 30, 1, 14, 1]));
    }

    [Fact]
    public void Uso_liga_na_hora_e_desliga_com_folga()
    {
        var usando = false;
        var u = new Uso(() => usando);
        Assert.False(u.Precisa(0)); // conectou sem ninguém usando: sem folga
        usando = true;
        Assert.True(u.Precisa(1_000_000));
        usando = false;
        Assert.True(u.Precisa(Uso.FolgaUs));
        Assert.False(u.Precisa(1_000_000 + Uso.FolgaUs));
        usando = true;
        Assert.True(u.Precisa(90_000_000));
    }

    [Fact]
    public void Relogio_usa_o_ping_mais_rapido()
    {
        var r = new RelogioRemoto();
        r.Registrar(new(T0: 1000, Chegada: 501_500, Saida: 501_600), 2100); // 500000 à frente, 1000 de rede
        r.Registrar(new(T0: 5000, Chegada: 545_000, Saida: 545_000), 46_000); // ida lenta: ignorado
        Assert.Equal(1000, r.IdaEVoltaUs);
        Assert.Equal(7000, r.ParaPc(507_000));
    }

    [Fact]
    public void Medidor_conta_percentis_perdas_e_pausas()
    {
        var m = new Medidor();
        for (uint i = 0; i < 100; i++) m.Quadro(i < 50 ? i : i + 3, i < 90 ? 50_500 : 200_500, i * 33_333L + (i >= 50 ? 400_000 : 0));
        var r = m.Ler(zerar: true);
        Assert.Equal((100, 3L, 50.0, 200.0), (r.Quadros, r.Perdidos, r.MedianaMs, r.P95Ms));
        Assert.InRange(r.MaiorPausaMs, 433, 434);
        m.NovaConexao();
        m.Quadro(0, null, 10_000_000);
        Assert.Equal(0, m.Ler().Perdidos);
        Assert.True(double.IsNaN(m.Ler().MedianaMs));
        m.Ler(zerar: true);
        Assert.Equal(0, m.Ler().Fps);
    }
}

public class MedidorComQuedaTestes
{
    [Fact]
    public void Tempo_sem_conexao_nao_baixa_o_fps()
    {
        var m = new Medidor();
        long t = 0;
        void Segundos(int n) { for (uint i = 0; i < n * 20; i++) m.Quadro(i, 100_000, t += 50_000); }
        m.NovaConexao();
        Segundos(60);
        t += 35 * 60_000_000L;
        m.NovaConexao();
        Segundos(60);
        var r = m.Ler();
        Assert.InRange(r.Fps, 19.9, 20.1);
        Assert.InRange(r.Segundos, 119, 121);
        Assert.InRange(r.ForaDoArSegundos, 2100, 2101);
        Assert.Equal(50, r.MaiorPausaMs, 1.0);
        Assert.Equal(0, r.Perdidos);
    }
}
