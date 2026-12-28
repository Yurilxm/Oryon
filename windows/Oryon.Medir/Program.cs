// Mede a Etapa 2: atraso da captura no celular até a imagem decodificada no PC.
using Oryon.Core;

Console.OutputEncoding = System.Text.Encoding.UTF8;
var opcoes = new Dictionary<string, string>();
for (var i = 0; i + 1 < args.Length; i += 2) opcoes[args[i]] = args[i + 1];
var guardada = Configuracao.Ler();
var endereco = opcoes.GetValueOrDefault("--endereco") ?? guardada?.Endereco; // se mudou, procura na rede
var codigo = opcoes.GetValueOrDefault("--codigo") ?? guardada?.Codigo;
var segundos = int.Parse(opcoes.GetValueOrDefault("--segundos") ?? "600");
if (args.Length % 2 != 0 || endereco is null || codigo is null || Codigo.Segredo(codigo) is not { } segredo)
{
    Console.WriteLine("Uso: oryon-medir [--segundos 600] [--endereco IP --codigo \"ABCD EFGH IJKL MNOP\"]");
    Console.WriteLine("Sem endereço e código, usa os do último celular conectado pelo app.");
    return 2;
}

using var fim = new CancellationTokenSource();
Console.CancelKeyPress += (_, e) => { e.Cancel = true; fim.Cancel(); };
var cliente = new Cliente(new TransporteLocal(segredo, endereco), segredo);
var quedas = 0;
var conectado = false;
var parada = new TaskCompletionSource(); // a pessoa tocou em Parar no celular: não é queda
Formato? formato = null;
cliente.MudouSituacao += s =>
{
    Console.WriteLine($"[{DateTime.Now:HH:mm:ss}] {s}");
    if (s == Situacao.Parado) parada.TrySetResult();
    else if (conectado && s is not (Situacao.Conectado or Situacao.CameraOcupada)) quedas++;
    conectado = s == Situacao.Conectado;
};
cliente.Imagem += (_, f) =>
{
    if (formato == f) return;
    formato = f;
    Console.WriteLine($"[{DateTime.Now:HH:mm:ss}] {f.Largura}x{f.Altura}, rotação {f.Rotacao}°, {(f.Frontal ? "frontal" : "traseira")}");
};

var trabalho = cliente.ExecutarAsync(fim.Token);
var espera = Task.Delay(TimeSpan.FromSeconds(20));
while (cliente.Medidor.Ler().Quadros < 30 && !trabalho.IsCompleted && !espera.IsCompleted) await Task.Delay(50);
if (cliente.Medidor.Ler().Quadros < 30)
{
    Console.WriteLine("FALHA: o vídeo não começou.");
    return 1;
}
cliente.Medidor.Ler(zerar: true); // o começo da câmera não conta
quedas = 0;

// Resumos por intervalo mostram se o atraso cresce com o tempo
var passo = Math.Max(5, segundos / 10);
var partes = new List<Resumo>();
Console.WriteLine($"Medindo {segundos} s\n   até  quadros   fps  mediana   p95  máximo  perdidos  maior pausa");
var relogio = System.Diagnostics.Stopwatch.StartNew();
bool Interrompida() => trabalho.IsCompleted || fim.IsCancellationRequested || parada.Task.IsCompleted;
for (var alvo = Math.Min(passo, segundos); ; alvo = Math.Min(alvo + passo, segundos))
{
    var falta = TimeSpan.FromSeconds(alvo) - relogio.Elapsed;
    if (falta > TimeSpan.Zero) await Task.WhenAny(Task.Delay(falta), trabalho, parada.Task);
    var feito = relogio.Elapsed.TotalSeconds;
    var r = cliente.Medidor.Ler(zerar: true);
    partes.Add(r);
    Console.WriteLine($"{feito,5:F0}s {r.Quadros,8} {r.Fps,5:F1} {r.MedianaMs,5:F0} ms {r.P95Ms,3:F0} ms {r.MaximoMs,4:F0} ms {r.Perdidos,9} {r.MaiorPausaMs,9:F0} ms");
    if (Interrompida() || alvo == segundos) break;
}
relogio.Stop();
var completo = !Interrompida();
var medido = relogio.Elapsed.TotalSeconds;
fim.Cancel();
try { await trabalho; } catch (OperationCanceledException) { }

var mediana = partes.Select(p => p.MedianaMs).Order().ElementAt(partes.Count / 2);
var p95 = partes.Max(p => p.P95Ms);
var fps = partes.Sum(p => p.Quadros) / medido;
var cresceu = partes[^1].MedianaMs - partes[0].MedianaMs;
Console.WriteLine($"\nIda e volta da rede: {cliente.Relogio.IdaEVoltaUs / 1000.0:F1} ms (margem do atraso: ± metade disso)");
Console.WriteLine($"Quedas: {quedas}");
var tudo = Conferir("tempo completo", completo, $"{medido:F0} de {segundos} s{(parada.Task.IsCompleted ? ", parada no celular" : "")}")
    & Conferir("720p", formato is { Largura: 1280, Altura: 720 }, $"{formato?.Largura}x{formato?.Altura}")
    & Conferir("fps ≥ 28", fps >= 28, $"{fps:F1}")
    & Conferir("atraso medido desde a captura", !cliente.AtrasoIncompleto, cliente.AtrasoIncompleto ? "não: falta câmera e codificador" : "sim")
    & Conferir("mediana ≤ 150 ms", mediana <= 150, $"{mediana:F0} ms")
    & Conferir("pior p95 ≤ 250 ms", p95 <= 250, $"{p95:F0} ms")
    & Conferir("atraso não cresce (≤ 30 ms)", cresceu <= 30, $"{cresceu:+0;-0;0} ms")
    & Conferir("sem quedas", quedas == 0, $"{quedas}");
return tudo ? 0 : 1;

static bool Conferir(string nome, bool certo, string valor)
{
    Console.WriteLine($"{(certo ? "OK   " : "FALHA")} {nome}: {valor}");
    return certo;
}
