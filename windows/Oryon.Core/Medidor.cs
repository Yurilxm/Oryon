using System.Diagnostics;

namespace Oryon.Core;

public static class Relogio
{
    public static long AgoraUs => Stopwatch.GetElapsedTime(0).Ticks / 10;
}

/// <summary>Diferença entre o relógio do celular e o do PC, pelo PING de menor ida e volta.</summary>
public sealed class RelogioRemoto
{
    private const int Janela = 30;
    private readonly Queue<(long Ida, long Diferenca)> _amostras = new();
    private readonly Lock _trava = new();
    private long _diferenca;

    public bool Pronto { get; private set; }
    public long IdaEVoltaUs { get; private set; }

    public void Registrar(Pong p, long t3)
    {
        var ida = t3 - p.T0 - (p.Saida - p.Chegada);
        if (ida < 0) return;
        lock (_trava)
        {
            _amostras.Enqueue((ida, (p.Chegada - p.T0 + (p.Saida - t3)) / 2));
            if (_amostras.Count > Janela) _amostras.Dequeue();
            var melhor = _amostras.MinBy(a => a.Ida);
            _diferenca = melhor.Diferenca;
            IdaEVoltaUs = melhor.Ida;
            Pronto = true;
        }
    }

    public long ParaPc(long doCelularUs)
    {
        lock (_trava) return doCelularUs - _diferenca;
    }
}

public sealed record Resumo(int Quadros, double Fps, double MedianaMs, double P95Ms, double MaximoMs, long Perdidos, double MaiorPausaMs, double Segundos, double ForaDoArSegundos);

/// <summary>Atraso e perdas. Guarda tudo em baldes de 1 ms: medir por horas não gasta memória.</summary>
public sealed class Medidor
{
    private readonly Lock _trava = new();
    private readonly int[] _baldes = new int[5001];
    private int _quadros, _medidos;
    private long _perdidos, _primeiro, _ultimo, _maiorPausa, _fora;
    private bool _emenda;
    private double _maximo;
    private uint? _numero;

    /// <param name="atrasoUs">null enquanto os relógios não foram comparados</param>
    public void Quadro(uint numero, long? atrasoUs, long agoraUs)
    {
        lock (_trava)
        {
            if (_numero is { } anterior && numero > anterior + 1) _perdidos += numero - anterior - 1;
            _numero = numero;
            if (_quadros++ == 0) _primeiro = agoraUs;
            else if (_emenda) _fora += agoraUs - _ultimo;
            else _maiorPausa = Math.Max(_maiorPausa, agoraUs - _ultimo);
            _emenda = false;
            _ultimo = agoraUs;
            if (atrasoUs is not { } a) return;
            var ms = Math.Max(0, a / 1000.0);
            _maximo = Math.Max(_maximo, ms);
            _baldes[(int)Math.Min(ms, _baldes.Length - 1)]++;
            _medidos++;
        }
    }

    /// <summary>Conexão nova: a numeração recomeça, e o tempo sem conexão não conta como vídeo lento.</summary>
    public void NovaConexao()
    {
        lock (_trava) (_numero, _emenda) = (null, true);
    }

    /// <summary>Vídeo parado de propósito: o tempo não conta como vídeo lento.</summary>
    public void Pausa()
    {
        lock (_trava) _emenda = true;
    }

    public Resumo Ler(bool zerar = false)
    {
        lock (_trava)
        {
            var tempo = (_ultimo - _primeiro - _fora) / 1e6;
            var r = new Resumo(_quadros, _quadros > 1 && tempo > 0 ? (_quadros - 1) / tempo : 0, Percentil(0.5), Percentil(0.95), _maximo,
                _perdidos, _maiorPausa / 1000.0, _quadros > 1 ? tempo : 0, _fora / 1e6);
            if (zerar)
            {
                Array.Clear(_baldes);
                _quadros = _medidos = 0;
                _perdidos = _maiorPausa = _fora = 0;
                _maximo = 0;
            }
            return r;
        }
    }

    private double Percentil(double p)
    {
        if (_medidos == 0) return double.NaN;
        var alvo = (int)Math.Ceiling(_medidos * p);
        var soma = 0;
        for (var i = 0; i < _baldes.Length; i++)
            if ((soma += _baldes[i]) >= alvo) return i;
        return _baldes.Length - 1;
    }
}
