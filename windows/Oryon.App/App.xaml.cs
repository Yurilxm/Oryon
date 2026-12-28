using System.Windows;
using System.Windows.Threading;

namespace Oryon.App;

public partial class App : Application
{
    private Mutex? _unico;
    private EventWaitHandle? _mostrar;

    protected override void OnStartup(StartupEventArgs e)
    {
        // Dois abertos disputariam a mesma câmera: o segundo só mostra a janela do primeiro
        _mostrar = new EventWaitHandle(false, EventResetMode.AutoReset, @"Local\OryonMostrar");
        _unico = new Mutex(true, @"Local\OryonApp", out var primeiro);
        if (!primeiro)
        {
            _mostrar.Set();
            Shutdown();
            return;
        }
        base.OnStartup(e);
        ShutdownMode = ShutdownMode.OnExplicitShutdown; // a janela fecha para a bandeja
        var janela = new Janela();
        var bandeja = new Bandeja(janela);
        janela.Closed += (_, _) =>
        {
            bandeja.Dispose();
            Shutdown();
        };
        SessionEnding += (_, _) => janela.Sair();
        ThreadPool.RegisterWaitForSingleObject(_mostrar, (_, _) => Dispatcher.BeginInvoke(janela.Mostrar), null, Timeout.Infinite, executeOnlyOnce: false);
        if (!e.Args.Contains(Preferencias.NaBandeja)) janela.Show();
    }
}
