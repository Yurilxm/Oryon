// oryon-camera: confere a câmera virtual sem o Oryon.exe. Sem ele, ela mostra "Aguardando o celular".
#include <windows.h>
#include <initguid.h>
#include <dshow.h>

#include <atomic>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>
#include <thread>
#include <utility>

#include "CameraVirtual.h"
#include "Leitura.h"
#include "Oryon.h"
#include "Ponte.h"

using Microsoft::WRL::ComPtr;

namespace {

HANDLE g_sair = nullptr;

BOOL WINAPI aoFechar(DWORD) {
    SetEvent(g_sair);
    Sleep(3000); // tempo para a câmera ser retirada antes de o Windows encerrar o processo
    return TRUE;
}

int falha(const wchar_t* onde, HRESULT hr) {
    std::wprintf(L"FALHA em %ls: 0x%08lX\n", onde, static_cast<unsigned long>(hr));
    if (hr == E_ACCESSDENIED)
        std::wprintf(L"  Confira a permissão de câmera do Windows e se a DLL está em Arquivos de Programas.\n");
    if (hr == REGDB_E_CLASSNOTREG)
        std::wprintf(L"  A DLL não está registrada: rode scripts\\instalar-camera.ps1 como administrador.\n");
    return 1;
}

/// Percorre as câmeras do Media Foundation. Se `achada` vier, devolve a do Oryon.
HRESULT percorrerMf(bool mostrar, IMFMediaSource** achada) {
    ComPtr<IMFAttributes> filtro;
    HRESULT hr = MFCreateAttributes(&filtro, 1);
    if (FAILED(hr)) return hr;
    filtro->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
    IMFActivate** lista = nullptr;
    UINT32 n = 0;
    hr = MFEnumDeviceSources(filtro.Get(), &lista, &n);
    if (FAILED(hr)) return hr;
    HRESULT resultado = achada ? MF_E_NOT_FOUND : S_OK;
    for (UINT32 i = 0; i < n; ++i) {
        wchar_t* nome = nullptr;
        UINT32 l = 0;
        if (SUCCEEDED(lista[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &nome, &l))) {
            if (mostrar) std::wprintf(L"  %ls\n", nome);
            // O Windows pode acrescentar um sufixo ao nome
            if (achada && resultado == MF_E_NOT_FOUND && std::wcsncmp(nome, kNomeCamera, std::wcslen(kNomeCamera)) == 0)
                resultado = lista[i]->ActivateObject(IID_PPV_ARGS(achada));
            CoTaskMemFree(nome);
        }
        lista[i]->Release();
    }
    CoTaskMemFree(lista);
    if (mostrar && n == 0) std::wprintf(L"  (nenhuma)\n");
    return resultado;
}

HRESULT listarDirectShow() {
    ComPtr<ICreateDevEnum> criador;
    HRESULT hr = CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&criador));
    if (FAILED(hr)) return hr;
    ComPtr<IEnumMoniker> itens;
    hr = criador->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &itens, 0);
    if (hr != S_OK) {
        if (hr == S_FALSE) std::wprintf(L"  (nenhuma)\n");
        return hr;
    }
    ComPtr<IMoniker> item;
    while (itens->Next(1, item.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
        ComPtr<IPropertyBag> dados;
        if (FAILED(item->BindToStorage(nullptr, nullptr, IID_PPV_ARGS(&dados)))) continue;
        VARIANT nome;
        VariantInit(&nome);
        if (SUCCEEDED(dados->Read(L"FriendlyName", &nome, nullptr)) && nome.vt == VT_BSTR) std::wprintf(L"  %ls\n", nome.bstrVal);
        VariantClear(&nome);
    }
    return S_OK;
}

int listar() {
    std::wprintf(L"Media Foundation:\n");
    HRESULT hr = percorrerMf(true, nullptr);
    if (FAILED(hr)) return falha(L"listar Media Foundation", hr);
    std::wprintf(L"DirectShow:\n");
    hr = listarDirectShow();
    return FAILED(hr) ? falha(L"listar DirectShow", hr) : 0;
}

/// Faz o papel do Oryon.exe: prova que a câmera, dentro do serviço, aceita o vídeo deste usuário.
int conferirPonte() {
    ComPtr<IMFMediaSource> camera;
    const HRESULT hr = percorrerMf(false, &camera);
    if (FAILED(hr)) return falha(L"abrir a câmera pelo Windows", hr);
    constexpr BYTE tom = 77; // não existe na tela de espera
    std::atomic<bool> parar = false;
    std::thread programa([&] {
        ponte::Escritor escritor;
        while (!parar) {
            escritor.Publicar([&](const QuadroNv12& q) {
                std::memset(q.y, tom, ponte::kQuadro * 2 / 3);
                std::memset(q.uv, 128, ponte::kQuadro / 3);
            });
            Sleep(30);
        }
    });
    int chegaram = 0;
    const Medicao m = medir(camera.Get(), MFVideoFormat_NV12, kLargura, kAltura, 90, [&](const BYTE* y) {
        chegaram += std::abs(y[kLargura * 360 + 640] - tom) <= 1;
    });
    parar = true;
    programa.join();
    camera->Shutdown();
    const bool ok = chegaram >= 45;
    std::wprintf(L"%ls vídeo do programa: chegou em %d de %d quadros (0x%08lX)\n", ok ? L"OK   " : L"FALHA", chegaram, m.quadros,
                 static_cast<unsigned long>(m.hr));
    return ok ? 0 : 1;
}

int conferir() {
    int erros = 0;
    for (const auto& [formato, nome] : {std::pair{MFVideoFormat_NV12, L"NV12"}, std::pair{MFVideoFormat_YUY2, L"YUY2"}}) {
        ComPtr<IMFMediaSource> camera;
        const HRESULT hr = percorrerMf(false, &camera);
        if (FAILED(hr)) return falha(L"abrir a câmera pelo Windows", hr);
        const Medicao m = medir(camera.Get(), formato, kLargura, kAltura, 150);
        camera->Shutdown();
        const bool ok = m.viva(150);
        std::wprintf(L"%ls %ls: %d quadros, %zu diferentes, %.1f fps (0x%08lX)\n", ok ? L"OK   " : L"FALHA", nome, m.quadros,
                     m.diferentes, m.fps, static_cast<unsigned long>(m.hr));
        erros += !ok;
    }
    return erros ? 1 : 0;
}

int ajuda() {
    std::wprintf(L"oryon-camera ligar        câmera ativa até Ctrl+C\n"
                 L"oryon-camera testar       liga, lê vídeo pelo Windows, confere e desliga\n"
                 L"oryon-camera listar       câmeras vistas por Media Foundation e DirectShow\n"
                 L"oryon-camera permanente   câmera que continua após reiniciar o PC\n"
                 L"oryon-camera remover      retira a câmera permanente\n");
    return 2;
}

int executar(const std::wstring& comando) {
    if (comando == L"listar") return listar();
    const bool fixa = comando == L"permanente" || comando == L"remover";
    if (!fixa && comando != L"ligar" && comando != L"testar") return ajuda();

    ComPtr<IMFVirtualCamera> camera;
    HRESULT hr = criarCamera(fixa, &camera);
    if (FAILED(hr)) return falha(L"MFCreateVirtualCamera", hr);
    if (comando == L"remover") {
        hr = camera->Remove();
        if (FAILED(hr)) return falha(L"Remove", hr);
        std::wprintf(L"Câmera removida.\n");
        return 0;
    }
    hr = camera->Start(nullptr);
    if (FAILED(hr)) {
        camera->Remove();
        return falha(L"Start", hr);
    }
    if (comando == L"permanente") {
        std::wprintf(L"\"%ls\" instalada para este usuário. Para retirar: oryon-camera remover\n", kNomeCamera);
        return 0;
    }
    int codigo = 0;
    if (comando == L"testar") {
        codigo = listar();
        if (codigo == 0) codigo = conferir() | conferirPonte();
    } else {
        std::wprintf(L"\"%ls\" ligada. Ctrl+C para desligar.\n", kNomeCamera);
        WaitForSingleObject(g_sair, INFINITE);
    }
    hr = camera->Remove(); // só Remove: Shutdown antes dele encerraria a fonte duas vezes
    return FAILED(hr) ? falha(L"Remove", hr) : codigo;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    std::setlocale(LC_ALL, ".UTF8");
    g_sair = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    SetConsoleCtrlHandler(aoFechar, TRUE);
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr)) return falha(L"CoInitializeEx", hr);
    hr = MFStartup(MF_VERSION);
    if (FAILED(hr)) return falha(L"MFStartup", hr);
    const int codigo = argc == 2 ? executar(argv[1]) : ajuda();
    MFShutdown();
    CoUninitialize();
    return codigo;
}
