// H.264 → NV12 pelo decodificador do próprio Windows, e a entrega à câmera virtual.
// Interface em C para o P/Invoke.
// Cada decodificador pertence a uma chamada por vez; quem chama garante isso.
#include <windows.h>
#include <initguid.h>
#include <codecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <wmcodecdsp.h>
#include <wrl/client.h>

#include <cstring>
#include <new>
#include <vector>

#include "CameraVirtual.h"
#include "Imagem.h"
#include "Ponte.h"

using Microsoft::WRL::ComPtr;

#define TENTE(expr) do { const HRESULT hr_ = (expr); if (FAILED(hr_)) return hr_; } while (0)
#define ORYON extern "C" __declspec(dllexport)

struct OryonImagem {
    int64_t tempo;
    int32_t largura;
    int32_t altura;
};

struct Decodificador {
    CO_MTA_USAGE_COOKIE com = nullptr;
    bool mf = false;
    ComPtr<IMFTransform> mft;
    int largura = 0, altura = 0;             // visíveis
    int passo = 0, linhas = 0;               // na memória, com o alinhamento do codec
    int recorteX = 0, recorteY = 0;
    std::vector<uint8_t> quadro;

    ~Decodificador() {
        mft.Reset();
        if (mf) MFShutdown();
        if (com) CoDecrementMTAUsage(com);
    }

    HRESULT Abrir() {
        TENTE(CoIncrementMTAUsage(&com));
        TENTE(MFStartup(MF_VERSION, MFSTARTUP_LITE));
        mf = true;
        TENTE(CoCreateInstance(CLSID_CMSH264DecoderMFT, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&mft)));
        ComPtr<IMFAttributes> a;
        TENTE(mft->GetAttributes(&a));
        TENTE(a->SetUINT32(CODECAPI_AVLowLatencyMode, TRUE)); // um quadro entra, um sai

        ComPtr<IMFMediaType> entrada;
        TENTE(MFCreateMediaType(&entrada));
        TENTE(entrada->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video));
        TENTE(entrada->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264));
        TENTE(entrada->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive));
        TENTE(mft->SetInputType(0, entrada.Get(), 0));
        TENTE(EscolherSaida());
        return mft->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    }

    HRESULT EscolherSaida() {
        for (DWORD i = 0;; ++i) {
            ComPtr<IMFMediaType> tipo;
            TENTE(mft->GetOutputAvailableType(0, i, &tipo));
            GUID formato{};
            TENTE(tipo->GetGUID(MF_MT_SUBTYPE, &formato));
            if (formato != MFVideoFormat_NV12) continue;
            TENTE(mft->SetOutputType(0, tipo.Get(), 0));

            UINT32 l = 0, a = 0, p = 0;
            MFGetAttributeSize(tipo.Get(), MF_MT_FRAME_SIZE, &l, &a); // ausente antes do primeiro quadro
            passo = SUCCEEDED(tipo->GetUINT32(MF_MT_DEFAULT_STRIDE, &p)) && static_cast<INT32>(p) > 0 ? int(p) : int(l);
            linhas = int(a);
            largura = int(l);
            altura = int(a);
            recorteX = recorteY = 0;
            MFVideoArea area{};
            if (SUCCEEDED(tipo->GetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE, reinterpret_cast<UINT8*>(&area), sizeof area, nullptr))) {
                recorteX = area.OffsetX.value & ~1;
                recorteY = area.OffsetY.value & ~1;
                largura = area.Area.cx;
                altura = area.Area.cy;
            }
            largura &= ~1;
            altura &= ~1;
            if (largura < 0 || altura < 0 || recorteX < 0 || recorteY < 0 || recorteX + largura > passo || recorteY + altura > linhas)
                return MF_E_INVALIDMEDIATYPE;
            return S_OK;
        }
    }

    HRESULT Enviar(const uint8_t* dados, DWORD n, LONGLONG tempo) {
        ComPtr<IMFSample> amostra;
        ComPtr<IMFMediaBuffer> buffer;
        TENTE(MFCreateSample(&amostra));
        TENTE(MFCreateMemoryBuffer(n, &buffer));
        BYTE* p = nullptr;
        TENTE(buffer->Lock(&p, nullptr, nullptr));
        std::memcpy(p, dados, n);
        buffer->Unlock();
        TENTE(buffer->SetCurrentLength(n));
        TENTE(amostra->AddBuffer(buffer.Get()));
        TENTE(amostra->SetSampleTime(tempo));
        return mft->ProcessInput(0, amostra.Get(), 0);
    }

    /// S_OK: há imagem nova em `quadro`. S_FALSE: o decodificador quer mais dados.
    HRESULT Receber(OryonImagem* imagem) {
        for (int tentativa = 0; tentativa < 4; ++tentativa) {
            MFT_OUTPUT_STREAM_INFO info{};
            TENTE(mft->GetOutputStreamInfo(0, &info));
            const bool delePropria = info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES);
            ComPtr<IMFSample> saida; // nova a cada quadro: o decodificador recusa uma já usada (E_FAIL)
            if (!delePropria) {
                ComPtr<IMFMediaBuffer> buffer;
                TENTE(MFCreateSample(&saida));
                TENTE(MFCreateAlignedMemoryBuffer(info.cbSize, MF_16_BYTE_ALIGNMENT, &buffer));
                TENTE(saida->AddBuffer(buffer.Get()));
            }
            MFT_OUTPUT_DATA_BUFFER b{};
            b.pSample = delePropria ? nullptr : saida.Get();
            DWORD estado = 0;
            const HRESULT hr = mft->ProcessOutput(0, 1, &b, &estado);
            ComPtr<IMFCollection> eventos;
            eventos.Attach(b.pEvents);
            ComPtr<IMFSample> recebida;
            if (delePropria) recebida.Attach(b.pSample);
            else recebida = saida;
            if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) return S_FALSE;
            if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {
                TENTE(EscolherSaida());
                continue;
            }
            TENTE(hr);
            return Copiar(recebida.Get(), imagem);
        }
        return MF_E_INVALIDMEDIATYPE;
    }

    HRESULT Copiar(IMFSample* amostra, OryonImagem* imagem) {
        ComPtr<IMFMediaBuffer> buffer;
        TENTE(amostra->ConvertToContiguousBuffer(&buffer));
        BYTE* p = nullptr;
        DWORD n = 0;
        TENTE(buffer->Lock(&p, nullptr, &n));
        const size_t y = size_t(passo) * linhas;
        const bool cabe = largura > 0 && altura > 0 && n >= y + y / 2;
        if (cabe) {
            quadro.resize(size_t(largura) * altura * 3 / 2);
            uint8_t* d = quadro.data();
            for (int j = 0; j < altura; ++j, d += largura)
                std::memcpy(d, p + size_t(recorteY + j) * passo + recorteX, largura);
            for (int j = 0; j < altura / 2; ++j, d += largura)
                std::memcpy(d, p + y + size_t(recorteY / 2 + j) * passo + recorteX, largura);
        }
        buffer->Unlock();
        if (!cabe) return MF_E_BUFFERTOOSMALL;
        LONGLONG tempo = 0;
        amostra->GetSampleTime(&tempo);
        *imagem = {tempo, largura, altura};
        return S_OK;
    }
};

ORYON HRESULT OryonCriar(Decodificador** saida) {
    if (!saida) return E_POINTER;
    *saida = nullptr;
    auto* d = new (std::nothrow) Decodificador;
    if (!d) return E_OUTOFMEMORY;
    const HRESULT hr = d->Abrir();
    if (FAILED(hr)) delete d;
    else *saida = d;
    return hr;
}

ORYON void OryonDestruir(Decodificador* d) { delete d; }

ORYON HRESULT OryonEnviar(Decodificador* d, const uint8_t* dados, int32_t n, int64_t tempo) {
    if (!d || !dados || n <= 0) return E_INVALIDARG;
    return d->Enviar(dados, DWORD(n), tempo);
}

ORYON HRESULT OryonReceber(Decodificador* d, OryonImagem* imagem) {
    if (!d || !imagem) return E_POINTER;
    try {
        return d->Receber(imagem);
    } catch (const std::bad_alloc&) {
        return E_OUTOFMEMORY;
    }
}

/// Última imagem recebida, em BGRA e já girada, sem folga entre as linhas.
ORYON HRESULT OryonBgra(Decodificador* d, uint8_t* destino, int32_t tamanho, int32_t rotacao) {
    if (!d || !destino || d->quadro.empty() || rotacao % 90 || rotacao < 0 || rotacao > 270) return E_INVALIDARG;
    const int l = d->largura, a = d->altura;
    if (tamanho < l * a * 4 || d->quadro.size() < size_t(l) * a * 3 / 2) return E_INVALIDARG;
    nv12ParaBgra({d->quadro.data(), l, d->quadro.data() + size_t(l) * a, l, l, a}, destino, (rotacao % 180 ? a : l) * 4, rotacao);
    return S_OK;
}

// Entrega à câmera virtual

ORYON ponte::Escritor* OryonPonteCriar(int32_t local) { return new (std::nothrow) ponte::Escritor(local != 0); }

ORYON void OryonPonteDestruir(ponte::Escritor* p) { delete p; }

/// Última imagem recebida, girada e ajustada a 1280x720. S_FALSE: nenhum app usou a câmera ainda.
ORYON HRESULT OryonPontePublicar(ponte::Escritor* p, Decodificador* d, int32_t rotacao) {
    if (!p || !d || d->quadro.empty() || rotacao % 90 || rotacao < 0 || rotacao > 270) return E_INVALIDARG;
    const int l = d->largura, a = d->altura;
    if (d->quadro.size() < size_t(l) * a * 3 / 2) return E_INVALIDARG;
    const QuadroNv12 origem{d->quadro.data(), l, d->quadro.data() + size_t(l) * a, l, l, a};
    return p->Publicar([&](const QuadroNv12& q) { compor(origem, rotacao, q); }) ? S_OK : S_FALSE;
}

ORYON int32_t OryonPonteEmUso(ponte::Escritor* p) { return p && p->EmUso(); }

struct CameraLigada {
    CO_MTA_USAGE_COOKIE com = nullptr;
    bool mf = false;
    ComPtr<IMFVirtualCamera> camera;

    ~CameraLigada() {
        if (camera) camera->Remove(); // só Remove: Shutdown antes dele encerraria a fonte duas vezes
        camera.Reset();
        if (mf) MFShutdown();
        if (com) CoDecrementMTAUsage(com);
    }

    HRESULT Ligar() {
        TENTE(CoIncrementMTAUsage(&com));
        TENTE(MFStartup(MF_VERSION));
        mf = true;
        TENTE(criarCamera(false, &camera));
        return camera->Start(nullptr);
    }
};

/// A câmera existe até OryonCameraDesligar ou o fim do processo.
ORYON HRESULT OryonCameraLigar(CameraLigada** saida) {
    if (!saida) return E_POINTER;
    *saida = nullptr;
    auto* c = new (std::nothrow) CameraLigada;
    if (!c) return E_OUTOFMEMORY;
    const HRESULT hr = c->Ligar();
    if (FAILED(hr)) delete c;
    else *saida = c;
    return hr;
}

ORYON void OryonCameraDesligar(CameraLigada* c) { delete c; }
