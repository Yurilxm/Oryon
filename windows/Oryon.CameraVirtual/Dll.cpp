#include "Ativador.h"

#include <atomic>
#include <string>

namespace {

HMODULE g_modulo = nullptr;
std::atomic<long> g_travas = 0;

const std::wstring kChave = std::wstring(L"Software\\Classes\\CLSID\\") + kClsidTexto;

class Fabrica : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IClassFactory> {
public:
    STDMETHODIMP CreateInstance(IUnknown* externo, REFIID riid, void** saida) override {
        if (!saida) return E_POINTER;
        *saida = nullptr;
        if (externo) return CLASS_E_NOAGGREGATION;
        ComPtr<Ativador> ativador;
        TENTE(Microsoft::WRL::MakeAndInitialize<Ativador>(&ativador));
        return ativador.CopyTo(riid, saida);
    }
    STDMETHODIMP LockServer(BOOL travar) override {
        travar ? ++g_travas : --g_travas;
        return S_OK;
    }
};

HRESULT gravar(HKEY chave, const wchar_t* nome, const std::wstring& valor) {
    return HRESULT_FROM_WIN32(RegSetValueExW(chave, nome, 0, REG_SZ, reinterpret_cast<const BYTE*>(valor.c_str()),
                                             static_cast<DWORD>((valor.size() + 1) * sizeof(wchar_t))));
}

} // namespace

BOOL APIENTRY DllMain(HMODULE modulo, DWORD motivo, LPVOID) {
    if (motivo == DLL_PROCESS_ATTACH) {
        g_modulo = modulo;
        DisableThreadLibraryCalls(modulo);
    }
    return TRUE;
}

STDAPI DllGetClassObject(REFCLSID clsid, REFIID riid, void** saida) {
    if (!saida) return E_POINTER;
    *saida = nullptr;
    if (clsid != CLSID_OryonCamera) return CLASS_E_CLASSNOTAVAILABLE;
    auto fabrica = Microsoft::WRL::Make<Fabrica>();
    return fabrica ? fabrica.CopyTo(riid, saida) : E_OUTOFMEMORY;
}

STDAPI DllCanUnloadNow() {
    using Microsoft::WRL::InProc;
    using Microsoft::WRL::Module;
    return g_travas == 0 && Module<InProc>::GetModule().GetObjectCount() == 0 ? S_OK : S_FALSE;
}

// HKLM, e não HKCU: quem carrega a DLL são serviços do Windows, com outra conta.
STDAPI DllRegisterServer() {
    wchar_t caminho[MAX_PATH];
    const DWORD n = GetModuleFileNameW(g_modulo, caminho, MAX_PATH);
    if (n == 0 || n == MAX_PATH) return E_FAIL;
    HKEY chave = nullptr;
    TENTE(HRESULT_FROM_WIN32(RegCreateKeyExW(HKEY_LOCAL_MACHINE, (kChave + L"\\InprocServer32").c_str(), 0, nullptr, 0,
                                             KEY_WRITE, nullptr, &chave, nullptr)));
    HRESULT hr = gravar(chave, nullptr, caminho);
    if (SUCCEEDED(hr)) hr = gravar(chave, L"ThreadingModel", L"Both");
    RegCloseKey(chave);
    return hr;
}

STDAPI DllUnregisterServer() {
    const LSTATUS s = RegDeleteTreeW(HKEY_LOCAL_MACHINE, kChave.c_str());
    return s == ERROR_FILE_NOT_FOUND ? S_OK : HRESULT_FROM_WIN32(s);
}
