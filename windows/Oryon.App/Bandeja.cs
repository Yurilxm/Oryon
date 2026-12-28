using Forms = System.Windows.Forms;

namespace Oryon.App;

/// <summary>Ícone perto do relógio: o Oryon segue funcionando com a janela fechada.</summary>
internal sealed class Bandeja : IDisposable
{
    private readonly Forms.NotifyIcon _icone;

    public Bandeja(Janela janela)
    {
        var camera = new Forms.ToolStripMenuItem("", null, (_, _) => janela.AlternarCamera());
        var comWindows = new Forms.ToolStripMenuItem("Iniciar com o Windows", null, (_, _) => Preferencias.ComWindows = !Preferencias.ComWindows);
        var menu = new Forms.ContextMenuStrip();
        menu.Items.AddRange([
            new Forms.ToolStripMenuItem("Abrir", null, (_, _) => janela.Mostrar()),
            camera,
            comWindows,
            new Forms.ToolStripSeparator(),
            new Forms.ToolStripMenuItem("Sair", null, (_, _) => janela.Sair()),
        ]);
        menu.Opening += (_, _) =>
        {
            camera.Text = janela.CameraLigada ? "Desligar câmera" : "Ligar câmera";
            camera.Enabled = janela.PodeAlternarCamera;
            comWindows.Checked = Preferencias.ComWindows;
        };
        _icone = new Forms.NotifyIcon
        {
            Icon = System.Drawing.Icon.ExtractAssociatedIcon(Environment.ProcessPath!),
            Text = "Oryon",
            ContextMenuStrip = menu,
            Visible = true,
        };
        _icone.MouseClick += (_, e) => { if (e.Button == Forms.MouseButtons.Left) janela.Mostrar(); };
        janela.Resumo += texto => _icone.Text = texto.Length > 127 ? texto[..127] : texto; // limite do Windows
        janela.FoiParaBandeja += () =>
        {
            if (Preferencias.AvisouBandeja) return;
            Preferencias.AvisouBandeja = true;
            _icone.ShowBalloonTip(5000, "O Oryon continua aberto", "Ele fica perto do relógio. Para encerrar, clique com o botão direito e escolha Sair.", Forms.ToolTipIcon.None);
        };
    }

    public void Dispose()
    {
        _icone.Visible = false; // senão o ícone fica até passar o mouse
        _icone.Dispose();
    }
}
