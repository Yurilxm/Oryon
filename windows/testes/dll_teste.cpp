// Carrega a DLL direto, sem registro nem administrador, e faz o papel do Windows.
#include <windows.h>
#include <initguid.h>
#include <cguid.h>

#include <cstdio>

#include "Leitura.h"
#include "Oryon.h"

using Microsoft::WRL::ComPtr;

static int erros = 0;
#define CONFERE(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++erros; } } while (0)

using ObterClasse = HRESULT(STDAPICALLTYPE*)(REFCLSID, REFIID, void**);
using PodeSoltar = HRESULT(STDAPICALLTYPE*)();

static void ler(IClassFactory* fabrica, REFGUID formato, const char* nome) {
    ComPtr<IMFActivate> ativador;
    ComPtr<IMFMediaSource> fonte;
    CONFERE(SUCCEEDED(fabrica->CreateInstance(nullptr, IID_PPV_ARGS(&ativador))));
    if (!ativador) return;
    CONFERE(SUCCEEDED(ativador->ActivateObject(IID_PPV_ARGS(&fonte))));
    if (!fonte) return;
    const Medicao m = medir(fonte.Get(), formato, kLargura, kAltura, 60);
    std::printf("%s: %d quadros, %zu diferentes, %.1f fps (0x%08lX)\n", nome, m.quadros, m.diferentes, m.fps,
                static_cast<unsigned long>(m.hr));
    CONFERE(m.viva(60));
    fonte->Shutdown();
    DWORD c = 0;
    CONFERE(fonte->GetCharacteristics(&c) == MF_E_SHUTDOWN);
    CONFERE(fonte->Shutdown() == MF_E_SHUTDOWN);
    CONFERE(SUCCEEDED(ativador->ShutdownObject()));
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    MFStartup(MF_VERSION);
    const HMODULE dll = LoadLibraryW(argv[1]);
    CONFERE(dll);
    if (!dll) return 1;
    const auto obter = reinterpret_cast<ObterClasse>(GetProcAddress(dll, "DllGetClassObject"));
    const auto pode = reinterpret_cast<PodeSoltar>(GetProcAddress(dll, "DllCanUnloadNow"));
    CONFERE(obter && pode);
    if (!obter || !pode) return 1;
    {
        ComPtr<IClassFactory> fabrica;
        CONFERE(obter(GUID_NULL, IID_PPV_ARGS(&fabrica)) == CLASS_E_CLASSNOTAVAILABLE);
        CONFERE(SUCCEEDED(obter(CLSID_OryonCamera, IID_PPV_ARGS(&fabrica))));
        if (!fabrica) return 1;
        ler(fabrica.Get(), MFVideoFormat_NV12, "NV12");
        ler(fabrica.Get(), MFVideoFormat_YUY2, "YUY2");
        // Abrir e fechar várias vezes, como um app que liga e desliga a câmera
        for (int i = 0; i < 20; ++i) {
            ComPtr<IMFActivate> ativador;
            ComPtr<IMFMediaSource> fonte;
            ComPtr<IMFPresentationDescriptor> pd;
            CONFERE(SUCCEEDED(fabrica->CreateInstance(nullptr, IID_PPV_ARGS(&ativador))));
            CONFERE(SUCCEEDED(ativador->ActivateObject(IID_PPV_ARGS(&fonte))));
            CONFERE(SUCCEEDED(fonte->CreatePresentationDescriptor(&pd)));
            PROPVARIANT inicio{};
            CONFERE(SUCCEEDED(fonte->Start(pd.Get(), nullptr, &inicio)));
            CONFERE(SUCCEEDED(fonte->Stop()));
            CONFERE(SUCCEEDED(fonte->Start(pd.Get(), nullptr, &inicio)));
            CONFERE(SUCCEEDED(fonte->Shutdown()));
        }
    }
    MFShutdown();
    CONFERE(pode() == S_OK); // nenhum objeto ficou vivo
    std::puts(erros ? "dll: FALHOU" : "dll: ok");
    CoUninitialize();
    return erros ? 1 : 0;
}
