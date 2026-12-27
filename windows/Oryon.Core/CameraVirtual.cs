using System.Runtime.InteropServices;
using Microsoft.Win32;

namespace Oryon.Core;

/// <summary>Liga a câmera no Windows e entrega o vídeo a ela. Pode ser usada de qualquer thread.</summary>
public sealed partial class CameraVirtual : IDisposable
{
    private const string Registro = @"SOFTWARE\Classes\CLSID\{7B0C4E52-9A3D-4F61-8E27-5D1A6C93B8F4}\InprocServer32";

    [LibraryImport("OryonNativo")] private static partial nint OryonPonteCriar(int local);
    [LibraryImport("OryonNativo")] private static partial void OryonPonteDestruir(nint p);
    [LibraryImport("OryonNativo")] private static partial int OryonPontePublicar(nint p, nint decodificador, int rotacao);
    [LibraryImport("OryonNativo")] private static partial int OryonPonteEmUso(nint p);
    [LibraryImport("OryonNativo")] private static partial int OryonCameraLigar(out nint c);
    [LibraryImport("OryonNativo")] private static partial void OryonCameraDesligar(nint c);

    // Travas separadas: ligar e desligar demoram, e o vídeo não pode esperar por isso
    private readonly Lock _travaCamera = new(), _travaPonte = new();
    private nint _camera, _ponte;
    private bool _fim;

    /// <param name="local">só para testes: usa a memória da sessão, e não a do serviço</param>
    public CameraVirtual(bool local = false) => _ponte = OryonPonteCriar(local ? 1 : 0);

    public static bool Instalada
    {
        get
        {
            using var chave = Registry.LocalMachine.OpenSubKey(Registro);
            return chave?.GetValue(null) is string dll && File.Exists(dll);
        }
    }

    /// <summary>Demora até alguns segundos.</summary>
    /// <exception cref="COMException">o Windows recusou</exception>
    public void Ligar()
    {
        lock (_travaCamera)
        {
            if (_fim || _camera != 0) return;
            Marshal.ThrowExceptionForHR(OryonCameraLigar(out _camera));
        }
    }

    public void Desligar()
    {
        lock (_travaCamera)
        {
            if (_camera != 0) OryonCameraDesligar(_camera);
            _camera = 0;
        }
    }

    /// <summary>Algum app recebeu imagem da câmera no último segundo.</summary>
    public bool EmUso
    {
        get { lock (_travaPonte) return _ponte != 0 && OryonPonteEmUso(_ponte) != 0; }
    }

    /// <summary>Entrega a última imagem decodificada, já de pé e em 1280x720.</summary>
    /// <returns>false se nenhum app abriu a câmera ainda</returns>
    public bool Publicar(Decodificador d, int rotacao)
    {
        lock (_travaPonte) return _ponte != 0 && OryonPontePublicar(_ponte, d.Ponteiro, rotacao) == 0;
    }

    public void Dispose()
    {
        lock (_travaCamera)
        {
            _fim = true;
            Desligar();
        }
        lock (_travaPonte)
        {
            if (_ponte != 0) OryonPonteDestruir(_ponte);
            _ponte = 0;
        }
    }
}
