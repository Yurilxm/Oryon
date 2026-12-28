#pragma once
// Lê quadros de uma fonte e mede se o vídeo está vivo. Usado pelo programa e pelos testes.
#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <functional>

struct Medicao {
    HRESULT hr = S_OK;
    int quadros = 0;
    int mudancas = 0; // quadros diferentes do anterior; a tela de espera se repete em ciclo, e isso é normal
    double fps = 0;
    bool viva(int pedidos) const {
        return SUCCEEDED(hr) && quadros == pedidos && mudancas >= pedidos * 9 / 10 && fps > 24 && fps < 36;
    }
};

inline Medicao medir(IMFMediaSource* fonte, REFGUID formato, UINT32 largura, UINT32 altura, int pedidos,
                     const std::function<void(const BYTE*)>& aoLer = {}) {
    using Microsoft::WRL::ComPtr;
    Medicao m;
    const auto passo = [&m](HRESULT hr) { m.hr = hr; return SUCCEEDED(hr); };
    ComPtr<IMFSourceReader> leitor;
    ComPtr<IMFMediaType> tipo;
    constexpr DWORD video = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
    if (!passo(MFCreateSourceReaderFromMediaSource(fonte, nullptr, &leitor)) || !passo(MFCreateMediaType(&tipo)) ||
        !passo(tipo->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video)) || !passo(tipo->SetGUID(MF_MT_SUBTYPE, formato)) ||
        !passo(MFSetAttributeSize(tipo.Get(), MF_MT_FRAME_SIZE, largura, altura)) ||
        !passo(leitor->SetCurrentMediaType(video, nullptr, tipo.Get())))
        return m;

    unsigned long long anterior = 0;
    LONGLONG primeiro = 0, ultimo = 0;
    const ULONGLONG limite = GetTickCount64() + 10'000 + pedidos * 100ULL;
    while (m.quadros < pedidos) {
        if (GetTickCount64() > limite) { m.hr = HRESULT_FROM_WIN32(ERROR_TIMEOUT); break; }
        DWORD estado = 0;
        LONGLONG tempo = 0;
        ComPtr<IMFSample> amostra;
        if (!passo(leitor->ReadSample(video, 0, nullptr, &estado, &tempo, &amostra))) break;
        if (estado & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM)) { m.hr = E_FAIL; break; }
        if (!amostra) continue;
        ComPtr<IMFMediaBuffer> buffer;
        BYTE* dados = nullptr;
        DWORD n = 0;
        if (!passo(amostra->ConvertToContiguousBuffer(&buffer)) || !passo(buffer->Lock(&dados, nullptr, &n))) break;
        if (aoLer) aoLer(dados);
        unsigned long long h = 14695981039346656037ULL; // FNV-1a
        for (DWORD i = 0; i < n; ++i) h = (h ^ dados[i]) * 1099511628211ULL;
        buffer->Unlock();
        m.mudancas += h != anterior;
        anterior = h;
        if (m.quadros++ == 0) primeiro = tempo;
        ultimo = tempo;
    }
    if (ultimo > primeiro) m.fps = (m.quadros - 1) * 1e7 / double(ultimo - primeiro);
    return m;
}
