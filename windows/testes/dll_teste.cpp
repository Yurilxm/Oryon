// Carrega a DLL direto, sem registro nem administrador, e faz o papel do Windows.
#include <windows.h>
#include <initguid.h>
#include <cguid.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#include "CameraVirtual.h"
#include "Leitura.h"
#include "Ponte.h"

using Microsoft::WRL::ComPtr;

static int erros = 0;
#define CONFERE(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++erros; } } while (0)

using ObterClasse = HRESULT(STDAPICALLTYPE*)(REFCLSID, REFIID, void**);
using PodeSoltar = HRESULT(STDAPICALLTYPE*)();

static std::wstring g_usuario;

static void ler(IClassFactory* fabrica, REFGUID formato, const char* nome, const std::function<void(const BYTE*)>& aoLer = {},
                bool exigirMovimento = true, int pedidos = 60) {
    ComPtr<IMFActivate> ativador;
    ComPtr<IMFMediaSource> fonte;
    CONFERE(SUCCEEDED(fabrica->CreateInstance(nullptr, IID_PPV_ARGS(&ativador))));
    if (!ativador) return;
    CONFERE(SUCCEEDED(ativador->SetString(ORYON_USUARIO, g_usuario.c_str())));
    CONFERE(SUCCEEDED(ativador->ActivateObject(IID_PPV_ARGS(&fonte))));
    if (!fonte) return;
    const Medicao m = medir(fonte.Get(), formato, kLargura, kAltura, pedidos, aoLer);
    std::printf("%s: %d quadros, %d com movimento, %.1f fps (0x%08lX)\n", nome, m.quadros, m.mudancas, m.fps,
                static_cast<unsigned long>(m.hr));
    CONFERE(exigirMovimento ? m.viva(pedidos) : m.quadros == pedidos);
    fonte->Shutdown();
    DWORD c = 0;
    CONFERE(fonte->GetCharacteristics(&c) == MF_E_SHUTDOWN);
    CONFERE(fonte->Shutdown() == MF_E_SHUTDOWN);
    CONFERE(SUCCEEDED(ativador->ShutdownObject()));
}

/// Vídeo ao vivo: um Oryon.exe de mentira publica a 30 fps e a hora vai escrita na imagem.
static void aoVivo(IClassFactory* fabrica) {
    std::atomic<bool> parar = false;
    std::atomic<int> publicados = 0;
    std::atomic<bool> emUso = false;
    std::thread celular([&] {
        ponte::Escritor escritor(true);
        // Sleep(33) viraria 47 ms: o relógio comum do Windows anda de 15,6 em 15,6 ms
        const HANDLE relogio = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        LARGE_INTEGER ja{};
        SetWaitableTimer(relogio, &ja, 33, nullptr, nullptr, FALSE);
        for (uint64_t i = 0; !parar; ++i) {
            WaitForSingleObject(relogio, INFINITE);
            const bool foi = escritor.Publicar([&](const QuadroNv12& q) {
                desenharTeste(q, i, i * 33);
                const int64_t t = ponte::agora();
                std::memcpy(q.y, &t, sizeof t);
            });
            publicados += foi;
            if (foi && escritor.EmUso()) emUso = true;
        }
        CloseHandle(relogio);
    });
    std::vector<double> idades;
    ler(fabrica, MFVideoFormat_NV12, "ao vivo NV12", [&](const BYTE* y) {
        int64_t t = 0;
        std::memcpy(&t, y, sizeof t);
        const double ms = (ponte::agora() - t) / 1e4;
        if (ms >= 0 && ms < 5000) idades.push_back(ms); // as primeiras são da tela de espera
    });
    CONFERE(idades.size() > 40);
    if (!idades.empty()) {
        std::sort(idades.begin(), idades.end());
        const double mediana = idades[idades.size() / 2], p95 = idades[idades.size() * 95 / 100];
        std::printf("atraso somado pela câmera: mediana %.1f ms, p95 %.1f ms\n", mediana, p95);
        CONFERE(mediana < 20 && p95 < 50);
    }
    CONFERE(publicados > 40 && emUso);
    // O app fecha e reabre a câmera com o Oryon.exe ligado. Na espera, este ponto é preto
    int vivos = 0;
    ler(fabrica, MFVideoFormat_YUY2, "ao vivo YUY2", [&](const BYTE* p) { vivos += p[(kLargura * 20 + 40) * 2] != 16; });
    CONFERE(vivos >= 55);
    parar = true;
    celular.join();
}

/// O celular some no meio: a última imagem fica até um segundo e volta a tela de espera.
static void celularSome(IClassFactory* fabrica) {
    ponte::Escritor escritor(true);
    int lidos = 0, branco = 0, preto = 0;
    ler(fabrica, MFVideoFormat_NV12, "celular some", [&](const BYTE* y) {
        if (++lidos <= 10) escritor.Publicar([&](const QuadroNv12& q) { std::memset(q.y, 200 + lidos, ponte::kQuadro); });
        else if (y[0] > 200) ++branco;
        else if (y[0] == 16) ++preto;
    }, false);
    std::printf("depois de sumir: %d repetidos, %d de espera\n", branco, preto);
    CONFERE(branco >= 10 && branco <= 31 && preto >= 15);
}

/// Sem saber de quem aceitar vídeo, a câmera não abre a memória para ninguém.
static void semUsuario(IClassFactory* fabrica) {
    const std::wstring antes = g_usuario;
    g_usuario.clear();
    ponte::Escritor escritor(true);
    bool abriu = false;
    ler(fabrica, MFVideoFormat_NV12, "sem usuario", [&](const BYTE*) { abriu |= escritor.Preparar(); });
    CONFERE(!abriu);
    g_usuario = antes;
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    MFStartup(MF_VERSION);
    CONFERE(SUCCEEDED(usuarioAtual(&g_usuario)));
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
        ler(fabrica.Get(), MFVideoFormat_NV12, "espera NV12", {}, true, 150);
        ler(fabrica.Get(), MFVideoFormat_YUY2, "espera YUY2");
        aoVivo(fabrica.Get());
        celularSome(fabrica.Get());
        semUsuario(fabrica.Get());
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
