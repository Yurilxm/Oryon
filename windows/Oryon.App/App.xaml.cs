using System.Windows;

namespace Oryon.App;

public partial class App : Application
{
    private Mutex? _unico;

    protected override void OnStartup(StartupEventArgs e)
    {
        // Dois abertos disputariam a mesma câmera
        _unico = new Mutex(true, @"Local\OryonApp", out var primeiro);
        if (!primeiro)
        {
            MessageBox.Show("O Oryon já está aberto.", "Oryon");
            Shutdown();
            return;
        }
        base.OnStartup(e);
        new Janela().Show();
    }
}
