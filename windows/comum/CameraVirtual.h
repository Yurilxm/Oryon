#pragma once
// Criação da câmera no Windows, igual no Oryon.exe e no oryon-camera.
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfvirtualcamera.h>
#include <sddl.h>

#include <string>

#include "Oryon.h"

inline HRESULT usuarioAtual(std::wstring* sid) {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return HRESULT_FROM_WIN32(GetLastError());
    BYTE dados[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
    DWORD n = 0;
    LPWSTR texto = nullptr;
    const bool ok = GetTokenInformation(token, TokenUser, dados, sizeof dados, &n) &&
                    ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(dados)->User.Sid, &texto);
    const HRESULT hr = ok ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    CloseHandle(token);
    if (ok) *sid = texto;
    LocalFree(texto);
    return hr;
}

/// Depois chame Start(nullptr); para retirar, Remove().
inline HRESULT criarCamera(bool permanente, IMFVirtualCamera** saida) {
    std::wstring sid;
    HRESULT hr = usuarioAtual(&sid);
    if (FAILED(hr)) return hr;
    IMFVirtualCamera* camera = nullptr;
    hr = MFCreateVirtualCamera(MFVirtualCameraType_SoftwareCameraSource,
                               permanente ? MFVirtualCameraLifetime_System : MFVirtualCameraLifetime_Session,
                               MFVirtualCameraAccess_CurrentUser, kNomeCamera, kClsidTexto, nullptr, 0, &camera);
    if (FAILED(hr)) return hr;
    // O Windows repassa os atributos à DLL quando a ativa
    hr = camera->SetString(ORYON_USUARIO, sid.c_str());
    if (FAILED(hr)) camera->Release();
    else *saida = camera;
    return hr;
}
