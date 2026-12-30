using System.Buffers.Binary;
using System.IO.MemoryMappedFiles;
using System.Net;
using System.Net.Security;
using System.Net.Sockets;
using System.Security.Authentication;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using Oryon.Core;
using Xunit;

namespace Oryon.Testes;

/// <summary>Faz o papel do celular, com TLS de verdade e vídeo gravado.</summary>
internal sealed class CelularFalso : IDisposable
{
    public static readonly byte[] Segredo = Codigo.Segredo("ORYONTESTE234567")!;
    public static readonly List<byte[]> Video = Separar(File.ReadAllBytes("teste.h264"));

    private readonly TcpListener _escuta = new(IPAddress.Loopback, 0);
    private readonly X509Certificate2 _certificado;
    private readonly CancellationTokenSource _fim = new();
    private int _conexoes;

    public int Porta => ((IPEndPoint)_escuta.LocalEndpoint).Port;
    public int Conexoes => _conexoes;
    public int PedidosDeChave;
    public bool MentirIdentidade { get; init; }
    public bool Mudo { get; init; }
    public int CairNoQuadro { get; init; } = -1;
    public int PausarNoQuadro { get; init; } = -1;
    public int EstragarQuadro { get; init; } = -1;
    public bool AceitaUso { get; init; }
    public System.Collections.Concurrent.ConcurrentQueue<bool> Usos { get; } = new();

    public CelularFalso()
    {
        using var chave = ECDsa.Create(ECCurve.NamedCurves.nistP256);
        using var c = new CertificateRequest("CN=fake", chave, HashAlgorithmName.SHA256)
            .CreateSelfSigned(DateTimeOffset.Now.AddDays(-1), DateTimeOffset.Now.AddDays(1));
        _certificado = X509CertificateLoader.LoadPkcs12(c.Export(X509ContentType.Pkcs12), null);
        _escuta.Start();
        _ = Task.Run(async () =>
        {
            while (true)
            {
                var tcp = await _escuta.AcceptTcpClientAsync(_fim.Token);
                _ = Task.Run(() => AtenderAsync(tcp, Interlocked.Increment(ref _conexoes)));
            }
        });
    }

    private async Task AtenderAsync(TcpClient tcp, int conexao)
    {
        using var fechar = tcp;
        var s = new SslStream(tcp.GetStream());
        await s.AuthenticateAsServerAsync(new SslServerAuthenticationOptions { ServerCertificate = _certificado, EnabledSslProtocols = SslProtocols.Tls13 });
        var meu = RandomNumberGenerator.GetBytes(32);
        await s.WriteAsync(Protocolo.Montar(Tipo.Ola, [1, .. meu]));
        var prova = await Protocolo.LerAsync(s, _fim.Token);
        var a = new Autenticacao(Segredo, _certificado.GetCertHash(HashAlgorithmName.SHA256));
        var dele = prova.Dados[..32];
        if (!prova.Dados[32..].SequenceEqual(a.ProvaDoPc(meu, dele)))
        {
            await s.WriteAsync(Protocolo.Montar(Tipo.Fim, [(byte)MotivoFim.CodigoErrado]));
            await Task.Delay(500);
            return;
        }
        await s.WriteAsync(Protocolo.Montar(Tipo.ProvaCelular, MentirIdentidade ? new byte[32] : a.ProvaDoCelular(meu, dele)));
        if (Mudo) { await Task.Delay(-1, _fim.Token); }

        var trava = new SemaphoreSlim(1);
        async Task Enviar(byte[] m) { await trava.WaitAsync(); try { await s.WriteAsync(m); } finally { trava.Release(); } }
        var semUso = false;
        _ = Task.Run(async () =>
        {
            while (true)
            {
                var m = await Protocolo.LerAsync(s, _fim.Token);
                if (m.Tipo == Tipo.PedirChave) Interlocked.Increment(ref PedidosDeChave);
                if (m.Tipo == Tipo.Uso)
                {
                    Usos.Enqueue(m.Dados[0] == 1);
                    Volatile.Write(ref semUso, m.Dados[0] == 0);
                }
                if (m.Tipo != Tipo.Ping) continue;
                var d = new byte[24];
                m.Dados.CopyTo(d, 0);
                BinaryPrimitives.WriteInt64BigEndian(d.AsSpan(8), Relogio.AgoraUs + 9_000_000);
                BinaryPrimitives.WriteInt64BigEndian(d.AsSpan(16), Relogio.AgoraUs + 9_000_000);
                await Enviar(Protocolo.Montar(Tipo.Pong, d));
            }
        });
        await Enviar(Protocolo.Montar(Tipo.Config, [5, 0, 2, 208, 30, 0, 90, 0]));
        for (var i = 0; ; i++)
        {
            if (conexao == 1 && i == CairNoQuadro) return;
            if (i == PausarNoQuadro)
            {
                await Enviar(Protocolo.Montar(Tipo.Pausa));
                await Task.Delay(1000);
            }
            if (Volatile.Read(ref semUso))
            {
                await Enviar(Protocolo.Montar(Tipo.Pausa));
                await Enviar(Protocolo.Montar(Tipo.Quadro, Quadro(i))); // a sobra que cruza com a pausa
                while (Volatile.Read(ref semUso)) await Task.Delay(10, _fim.Token);
                i += Video.Count - i % Video.Count; // a câmera volta em um quadro-chave
            }
            await Enviar(Protocolo.Montar(Tipo.Quadro, Quadro(i)));
            await Task.Delay(15);
        }

        byte[] Quadro(int i)
        {
            var video = Video[i % Video.Count];
            var d = new byte[21 + video.Length];
            BinaryPrimitives.WriteInt32BigEndian(d, i);
            d[4] = (byte)((i % 30 == 0 ? 1 : 0) | (AceitaUso ? 4 : 0));
            // Relógio 9 s à frente e 20 ms de "captura"
            BinaryPrimitives.WriteInt64BigEndian(d.AsSpan(5), Relogio.AgoraUs + 9_000_000 - 20_000);
            video.CopyTo(d, 21);
            if (i == EstragarQuadro) Random.Shared.NextBytes(d.AsSpan(21));
            return d;
        }
    }

    /// <summary>O arquivo foi gerado com um delimitador (NAL 9) antes de cada quadro.</summary>
    private static List<byte[]> Separar(byte[] tudo)
    {
        byte[] marca = [0, 0, 0, 1, 9];
        var inicios = new List<int>();
        for (var i = 0; (i = tudo.AsSpan(i).IndexOf(marca) is var p and >= 0 ? i + p : -1) >= 0; i++) inicios.Add(i);
        return [.. inicios.Select((de, n) => tudo[de..(n + 1 < inicios.Count ? inicios[n + 1] : tudo.Length)])];
    }

    public void Dispose()
    {
        _fim.Cancel();
        _escuta.Stop();
    }
}

public class IntegracaoTestes
{
    private static async Task<(Situacao? Fim, List<Situacao> Vistas, Cliente C)> Rodar(CelularFalso celular, Func<Cliente, bool> chega,
        byte[]? segredo = null, Action<Decodificador, Formato>? aoReceber = null)
    {
        var cliente = new Cliente(new TransporteTls("127.0.0.1", celular.Porta), segredo ?? CelularFalso.Segredo);
        var vistas = new List<Situacao>();
        cliente.MudouSituacao += vistas.Add;
        if (aoReceber is not null) cliente.Imagem += aoReceber;
        using var parar = new CancellationTokenSource(TimeSpan.FromSeconds(20));
        var trabalho = Task.Run(() => cliente.ExecutarAsync(parar.Token));
        while (!trabalho.IsCompleted && !chega(cliente) && !parar.IsCancellationRequested) await Task.Delay(20);
        Assert.False(parar.IsCancellationRequested, "Demorou demais: " + string.Join(", ", vistas));
        if (trabalho.IsCompleted) return (await trabalho, vistas, cliente);
        parar.Cancel();
        await Assert.ThrowsAnyAsync<OperationCanceledException>(() => trabalho);
        return (null, vistas, cliente);
    }

    [Fact]
    public void Decodificador_devolve_cada_quadro_na_hora()
    {
        Assert.Equal(60, CelularFalso.Video.Count);
        using var d = new Decodificador();
        Assert.All(CelularFalso.Video, q => Assert.Equal(1, d.Decodificar(q, 0)));
        Assert.Equal((1280, 720), (d.Largura, d.Altura));
        var bgra = new byte[1280 * 720 * 4];
        d.CopiarBgra(bgra, 90);
        Assert.True(bgra.Distinct().Count() > 50, "imagem vazia");
        Assert.ThrowsAny<Exception>(() => d.CopiarBgra(new byte[10], 0));
    }

    [Fact]
    public async Task Video_chega_decodificado_com_o_atraso_certo()
    {
        using var celular = new CelularFalso();
        Formato? formato = null;
        var (_, _, c) = await Rodar(celular, c => c.Medidor.Ler().Quadros >= 90, aoReceber: (_, f) => formato = f);
        Assert.Equal(new Formato(1280, 720, 30, 90, false), formato);
        var r = c.Medidor.Ler();
        Assert.Equal(0, r.Perdidos);
        Assert.InRange(r.MedianaMs, 20, 60); // 20 ms simulados mais o caminho
    }

    /// <summary>Faz o papel da câmera: confere o formato da memória descrito em Ponte.h.</summary>
    [Fact]
    public async Task Video_em_pe_chega_a_camera_com_fundo_desfocado()
    {
        const int quadro = 1280 * 720 * 3 / 2;
        using var celular = new CelularFalso(); // rotação 90
        using var camera = new CameraVirtual(local: true);
        var publicados = 0;
        MemoryMappedFile? memoria = null;
        try
        {
            await Rodar(celular, c =>
            {
                // A câmera só aparece no meio do vídeo, como quando o app de chamada a abre depois
                if (memoria is null && c.Medidor.Ler().Quadros >= 10)
                {
                    Assert.Equal(0, publicados);
                    memoria = MemoryMappedFile.CreateNew(@"Local\OryonQuadros1", 4096 + 3 * quadro);
                    using var v = memoria.CreateViewAccessor();
                    v.Write(0, 0x4E59524F);
                }
                return publicados >= 30;
            }, aoReceber: (d, f) => { if (camera.Publicar(d, f.Rotacao)) publicados++; });

            using var vista = memoria!.CreateViewAccessor();
            var n = vista.ReadInt64(8);
            Assert.Equal(publicados, n);
            Assert.Equal(n * 2, vista.ReadInt64(24 + n % 3 * 16));
            var linha = new byte[1280];
            vista.ReadArray(4096 + n % 3 * quadro + 360 * 1280, linha, 0, 1280);
            // Desfocado: vizinhos quase iguais, sem o fundo todo ser uma cor só
            foreach (var lado in new[] { linha[..438], linha[842..] })
            {
                Assert.All(lado.Zip(lado.Skip(1)), p => Assert.InRange(Math.Abs(p.First - p.Second), 0, 3));
            }
            var tudo = new byte[1280 * 720];
            vista.ReadArray(4096 + n % 3 * quadro, tudo, 0, tudo.Length);
            Assert.True(tudo.Where((_, i) => i % 1280 < 438).Distinct().Count() > 5, "fundo liso");
            Assert.True(linha[438..842].Distinct().Count() > 5, "imagem vazia");
            Assert.False(camera.EmUso);
            vista.Write(16, Relogio.AgoraUs * 10);
            Assert.True(camera.EmUso);
        }
        finally { memoria?.Dispose(); }
    }

    /// <summary>O celular mudou de endereço: 127.0.0.9 é o antigo, e quem responde agora é 127.0.0.1.</summary>
    [Fact]
    public async Task Acha_o_celular_em_outro_endereco()
    {
        using var celular = new CelularFalso();
        using var udp = new UdpClient(new IPEndPoint(IPAddress.Loopback, celular.Porta));
        _ = Task.Run(async () =>
        {
            while (true)
            {
                var p = await udp.ReceiveAsync();
                var numero = p.Buffer[5..21];
                if (Procura.Pergunta(CelularFalso.Segredo, numero).SequenceEqual(p.Buffer))
                    await udp.SendAsync(Procura.Resposta(CelularFalso.Segredo, numero), p.RemoteEndPoint);
            }
        });
        IPAddress[] rede = [.. Enumerable.Range(1, 60).Select(i => IPAddress.Parse($"127.0.0.{i}"))];
        var transporte = new TransporteLocal(CelularFalso.Segredo, "127.0.0.9", celular.Porta, () => rede);
        await using (await transporte.ConectarAsync(default)) Assert.Equal("127.0.0.1", transporte.Endereco);

        // Outro código: o celular nem responde
        Assert.Null(await Procura.AcharAsync(new byte[10], rede, TimeSpan.FromMilliseconds(400), default, celular.Porta));
    }

    [Fact]
    public async Task Camera_ocupada_pausa_e_volta_na_mesma_conexao()
    {
        using var celular = new CelularFalso { PausarNoQuadro = 30 };
        var cliente = new Cliente(new TransporteTls("127.0.0.1", celular.Porta), CelularFalso.Segredo);
        var situacoes = new List<Situacao>();
        cliente.MudouSituacao += situacoes.Add;
        using var parar = new CancellationTokenSource(TimeSpan.FromSeconds(4));
        await Assert.ThrowsAnyAsync<OperationCanceledException>(() => cliente.ExecutarAsync(parar.Token));
        Assert.Equal([Situacao.Conectando, Situacao.Conectado, Situacao.CameraOcupada, Situacao.Conectado], situacoes);
        Assert.Equal(1, celular.Conexoes);
        var r = cliente.Sessao.Ler();
        Assert.True(r.Quadros > 60 && r.ForaDoArSegundos > 0.9 && r.MaiorPausaMs < 900, r.ToString());
    }

    [Fact]
    public async Task Sem_uso_o_celular_descansa_e_volta_na_mesma_conexao()
    {
        using var celular = new CelularFalso { AceitaUso = true };
        var usando = false;
        var cliente = new Cliente(new TransporteTls("127.0.0.1", celular.Porta), CelularFalso.Segredo, () => Volatile.Read(ref usando));
        var situacoes = new System.Collections.Concurrent.ConcurrentQueue<Situacao>();
        cliente.MudouSituacao += situacoes.Enqueue;
        using var parar = new CancellationTokenSource(TimeSpan.FromSeconds(20));
        var trabalho = Task.Run(() => cliente.ExecutarAsync(parar.Token));
        async Task Esperar(Func<bool> chega) { while (!chega()) await Task.Delay(20, parar.Token); }

        await Esperar(() => situacoes.Contains(Situacao.EmEspera));
        var antes = cliente.Sessao.Ler().Quadros;
        await Task.Delay(1500); // mais que um PING: a conexão tem de seguir viva
        Assert.Equal(antes, cliente.Sessao.Ler().Quadros);
        Volatile.Write(ref usando, true);
        await Esperar(() => cliente.Sessao.Ler().Quadros > antes + 30);
        parar.Cancel();
        await Assert.ThrowsAnyAsync<OperationCanceledException>(() => trabalho);

        Assert.Equal([Situacao.Conectando, Situacao.Conectado, Situacao.EmEspera, Situacao.Conectado], situacoes);
        Assert.Equal([false, true], celular.Usos);
        Assert.Equal(1, celular.Conexoes);
        Assert.True(cliente.Sessao.Ler().ForaDoArSegundos > 1.4, "o descanso contou como vídeo lento");
    }

    /// <summary>O celular ainda não atualizado cairia com uma mensagem que não conhece.</summary>
    [Fact]
    public async Task Celular_antigo_nao_recebe_o_aviso_de_uso()
    {
        using var celular = new CelularFalso();
        var cliente = new Cliente(new TransporteTls("127.0.0.1", celular.Porta), CelularFalso.Segredo, () => false);
        using var parar = new CancellationTokenSource(TimeSpan.FromSeconds(2));
        await Assert.ThrowsAnyAsync<OperationCanceledException>(() => cliente.ExecutarAsync(parar.Token));
        Assert.Empty(celular.Usos);
        Assert.True(cliente.Sessao.Ler().Quadros > 60);
    }

    [Fact]
    public async Task Codigo_errado_para_sem_insistir()
    {
        using var celular = new CelularFalso();
        var (fim, vistas, _) = await Rodar(celular, _ => false, new byte[10]);
        Assert.Equal(Situacao.CodigoErrado, fim);
        Assert.DoesNotContain(Situacao.Conectado, vistas);
        Assert.Equal(1, celular.Conexoes);
    }

    [Fact]
    public async Task Celular_que_nao_sabe_o_codigo_e_recusado()
    {
        using var celular = new CelularFalso { MentirIdentidade = true };
        var (fim, vistas, _) = await Rodar(celular, _ => false);
        Assert.Equal(Situacao.IdentidadeFalsa, fim);
        Assert.DoesNotContain(Situacao.Conectado, vistas);
    }

    [Fact]
    public async Task Reconecta_sozinho_depois_da_queda()
    {
        using var celular = new CelularFalso { CairNoQuadro = 40 };
        var (_, vistas, _) = await Rodar(celular, c => c.Medidor.Ler().Quadros >= 80);
        Assert.Equal(2, vistas.Count(s => s == Situacao.Conectado));
    }

    [Fact]
    public async Task Conexao_muda_e_abandonada()
    {
        using var celular = new CelularFalso { Mudo = true };
        var (_, vistas, _) = await Rodar(celular, _ => celular.Conexoes >= 2);
        Assert.Contains(Situacao.SemResposta, vistas);
    }

    [Fact]
    public async Task Quadro_estragado_nao_derruba_o_video()
    {
        using var celular = new CelularFalso { EstragarQuadro = 35 };
        var (_, vistas, _) = await Rodar(celular, c => c.Medidor.Ler().Quadros >= 100);
        Assert.Single(vistas, Situacao.Conectado);
    }
}
