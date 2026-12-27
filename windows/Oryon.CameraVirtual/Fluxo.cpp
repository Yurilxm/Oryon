#include "Fluxo.h"

#include <algorithm>

#include "Imagem.h"

namespace {

constexpr LONG kMaxPedidos = 1000;

/// O texto da tela de espera, embutido na DLL.
const uint8_t* textoDeEspera() {
    static const uint8_t* texto = [] {
        HMODULE eu = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&kMaxPedidos), &eu);
        const HRSRC r = FindResourceW(eu, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(10)); // 10 = RCDATA
        if (!r || SizeofResource(eu, r) != kTextoLargura * kTextoAltura) return static_cast<const uint8_t*>(nullptr);
        return static_cast<const uint8_t*>(LockResource(LoadResource(eu, r)));
    }();
    return texto;
}

HRESULT criarTipo(REFGUID formato, UINT32 passo, UINT32 bytes, IMFMediaType** saida) {
    ComPtr<IMFMediaType> t;
    TENTE(MFCreateMediaType(&t));
    TENTE(t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video));
    TENTE(t->SetGUID(MF_MT_SUBTYPE, formato));
    TENTE(t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive));
    TENTE(t->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE));
    TENTE(t->SetUINT32(MF_MT_FIXED_SIZE_SAMPLES, TRUE));
    TENTE(t->SetUINT32(MF_MT_DEFAULT_STRIDE, passo));
    TENTE(t->SetUINT32(MF_MT_SAMPLE_SIZE, bytes));
    TENTE(t->SetUINT32(MF_MT_AVG_BITRATE, bytes * 8 * kQuadrosPorSegundo));
    TENTE(t->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235));
    TENTE(t->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709));
    TENTE(MFSetAttributeSize(t.Get(), MF_MT_FRAME_SIZE, kLargura, kAltura));
    TENTE(MFSetAttributeRatio(t.Get(), MF_MT_FRAME_RATE, kQuadrosPorSegundo, 1));
    TENTE(MFSetAttributeRatio(t.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1));
    *saida = t.Detach();
    return S_OK;
}

} // namespace

HRESULT Fluxo::RuntimeClassInitialize(IMFMediaSource* fonte, const std::wstring& usuario) {
    fonte_ = fonte;
    usuario_ = usuario;
    if (!textoDeEspera()) return E_UNEXPECTED;
    parar_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!parar_) return HRESULT_FROM_WIN32(GetLastError());
    TENTE(MFCreateEventQueue(&fila_));
    TENTE(MFCreateAttributes(&atributos_, 4));
    TENTE(atributos_->SetGUID(MF_DEVICESTREAM_STREAM_CATEGORY, PINNAME_VIDEO_CAPTURE));
    TENTE(atributos_->SetUINT32(MF_DEVICESTREAM_STREAM_ID, 0));
    TENTE(atributos_->SetUINT32(MF_DEVICESTREAM_FRAMESERVER_SHARED, 1));
    TENTE(atributos_->SetUINT32(MF_DEVICESTREAM_ATTRIBUTE_FRAMESOURCE_TYPES, MFFrameSourceTypes_Color));

    ComPtr<IMFMediaType> nv12, yuy2;
    TENTE(criarTipo(MFVideoFormat_NV12, kLargura, kLargura * kAltura * 3 / 2, &nv12));
    TENTE(criarTipo(MFVideoFormat_YUY2, kLargura * 2, kLargura * kAltura * 2, &yuy2));
    IMFMediaType* tipos[] = {nv12.Get(), yuy2.Get()};
    TENTE(MFCreateStreamDescriptor(0, ARRAYSIZE(tipos), tipos, &descritor_));
    ComPtr<IMFMediaTypeHandler> tratador;
    TENTE(descritor_->GetMediaTypeHandler(&tratador));
    TENTE(tratador->SetCurrentMediaType(nv12.Get()));
    return atributos_->CopyAllItems(descritor_.Get());
}

Fluxo::~Fluxo() {
    PararThread();
    if (haPedido_) CloseHandle(haPedido_);
    if (parar_) CloseHandle(parar_);
}

HRESULT Fluxo::Iniciar(IMFMediaType* tipo) {
    if (!tipo) return E_POINTER;
    std::lock_guard umaPorVez(transicao_);
    PararThread();

    GUID formato{};
    TENTE(tipo->GetGUID(MF_MT_SUBTYPE, &formato));
    if (formato != MFVideoFormat_NV12 && formato != MFVideoFormat_YUY2) return MF_E_INVALIDMEDIATYPE;

    ComPtr<IMFMediaEventQueue> fila;
    {
        std::lock_guard g(trava_);
        if (!fila_) return MF_E_SHUTDOWN;
        // O Frame Server entrega o alocador dele; fora dele (testes) usamos um próprio
        if (!alocador_) TENTE(MFCreateVideoSampleAllocatorEx(IID_PPV_ARGS(&alocador_)));
        alocador_->UninitializeSampleAllocator();
        TENTE(alocador_->InitializeSampleAllocator(10, tipo));
        pedidos_.clear();
        if (haPedido_) CloseHandle(haPedido_);
        haPedido_ = CreateSemaphoreW(nullptr, 0, kMaxPedidos, nullptr);
        if (!haPedido_) return HRESULT_FROM_WIN32(GetLastError());
        formato_ = formato;
        entregue_ = 0;
        // Sem a memória compartilhada a câmera ainda serve a tela de espera, com o aviso de erro
        if (!ponte_.Aberta()) ponte_.Criar(usuario_);
        ResetEvent(parar_);
        estado_ = MF_STREAM_STATE_RUNNING;
        fila = fila_;
    }
    // Antes da thread: nenhum quadro pode chegar antes do aviso de início
    TENTE(fila->QueueEventParamVar(MEStreamStarted, GUID_NULL, S_OK, nullptr));
    try {
        thread_ = std::thread(&Fluxo::Produzir, this);
    } catch (...) {
        std::lock_guard g(trava_);
        estado_ = MF_STREAM_STATE_STOPPED;
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

void Fluxo::PararThread() {
    if (!thread_.joinable()) return;
    SetEvent(parar_);
    thread_.join();
}

HRESULT Fluxo::Parar() {
    std::lock_guard umaPorVez(transicao_);
    PararThread();
    ComPtr<IMFMediaEventQueue> fila;
    {
        std::lock_guard g(trava_);
        if (!fila_) return MF_E_SHUTDOWN;
        if (estado_ == MF_STREAM_STATE_STOPPED) return S_OK;
        pedidos_.clear();
        ponte_.Fechar();
        if (alocador_) alocador_->UninitializeSampleAllocator();
        estado_ = MF_STREAM_STATE_STOPPED;
        fila = fila_;
    }
    return fila->QueueEventParamVar(MEStreamStopped, GUID_NULL, S_OK, nullptr);
}

void Fluxo::Encerrar() {
    std::lock_guard umaPorVez(transicao_);
    PararThread();
    std::lock_guard g(trava_);
    ponte_.Fechar();
    if (fila_) fila_->Shutdown();
    if (alocador_) alocador_->UninitializeSampleAllocator();
    pedidos_.clear();
    estado_ = MF_STREAM_STATE_STOPPED;
    fila_.Reset();
    alocador_.Reset();
    descritor_.Reset();
    fonte_.Reset(); // desfaz o ciclo fonte <-> fluxo
}

HRESULT Fluxo::UsarAlocador(IUnknown* alocador) {
    if (!alocador) return E_POINTER;
    ComPtr<IMFVideoSampleAllocator> novo;
    TENTE(alocador->QueryInterface(IID_PPV_ARGS(&novo)));
    std::lock_guard g(trava_);
    if (!fila_) return MF_E_SHUTDOWN;
    if (estado_ != MF_STREAM_STATE_STOPPED) return MF_E_INVALIDREQUEST;
    alocador_ = novo;
    return S_OK;
}

HRESULT Fluxo::Atributos(IMFAttributes** saida) {
    if (!saida) return E_POINTER;
    return atributos_.CopyTo(saida);
}

HRESULT Fluxo::Descritor(IMFStreamDescriptor** saida) {
    if (!saida) return E_POINTER;
    std::lock_guard g(trava_);
    return descritor_ ? descritor_.CopyTo(saida) : MF_E_SHUTDOWN;
}

void Fluxo::Produzir() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const HANDLE relogio = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    const HANDLE porPedido[] = {parar_, haPedido_};
    LONGLONG ultimaEntrega = 0;
    uint64_t numero = 0;

    while (relogio && WaitForMultipleObjects(2, porPedido, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
        if (!EsperarImagem(relogio, ultimaEntrega)) break;
        ultimaEntrega = MFGetSystemTime();

        ComPtr<IUnknown> token;
        {
            std::lock_guard g(trava_);
            if (pedidos_.empty()) continue;
            token = pedidos_.front();
            pedidos_.pop_front();
        }
        const HRESULT hr = Entregar(token.Get(), numero);
        if (hr == MF_E_SAMPLEALLOCATOR_EMPTY) {
            // O app ainda segura todos os quadros: tenta de novo no próximo intervalo
            std::lock_guard g(trava_);
            pedidos_.push_front(token);
            ReleaseSemaphore(haPedido_, 1, nullptr);
        } else if (FAILED(hr)) {
            QueueEvent(MEError, GUID_NULL, hr, nullptr);
            break;
        } else {
            ++numero;
        }
    }
    if (relogio) CloseHandle(relogio);
    else QueueEvent(MEError, GUID_NULL, E_FAIL, nullptr);
    if (SUCCEEDED(com)) CoUninitialize();
}

/// Entrega assim que o celular manda uma imagem nova, em vez de seguir um relógio próprio, que
/// somaria até um quadro de atraso. Se ela não vem, repete a última para o vídeo não parar.
/// @return false se é para parar
bool Fluxo::EsperarImagem(HANDLE relogio, LONGLONG ultimaEntrega) {
    const HANDLE eventos[] = {parar_, relogio};
    const LONGLONG cedo = ultimaEntrega + kDuracaoQuadro * 2 / 3; // segura rajadas da rede
    const LONGLONG tarde = ultimaEntrega + (entregue_ ? kDuracaoQuadro * 3 / 2 : kDuracaoQuadro);
    for (;;) {
        const LONGLONG agora = MFGetSystemTime();
        if (agora >= tarde) return true;
        if (agora >= cedo) {
            const uint64_t n = ponte_.Ultimo();
            if (n != 0 && n != entregue_) return true;
        }
        LARGE_INTEGER espera;
        espera.QuadPart = -(agora < cedo ? cedo - agora : std::min<LONGLONG>(tarde - agora, 20'000)); // olha a cada 2 ms
        SetWaitableTimer(relogio, &espera, 0, nullptr, nullptr, FALSE);
        if (WaitForMultipleObjects(2, eventos, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) return false;
    }
}

HRESULT Fluxo::Entregar(IUnknown* token, uint64_t numero) {
    ComPtr<IMFVideoSampleAllocator> alocador;
    ComPtr<IMFMediaEventQueue> fila;
    {
        std::lock_guard g(trava_);
        if (!fila_ || !alocador_) return MF_E_SHUTDOWN;
        alocador = alocador_;
        fila = fila_;
    }
    ComPtr<IMFSample> amostra;
    TENTE(alocador->AllocateSample(&amostra));
    TENTE(Preencher(amostra.Get(), numero));
    TENTE(amostra->SetSampleTime(MFGetSystemTime()));
    TENTE(amostra->SetSampleDuration(kDuracaoQuadro));
    if (token) TENTE(amostra->SetUnknown(MFSampleExtension_Token, token));
    return fila->QueueEventParamUnk(MEMediaSample, GUID_NULL, S_OK, amostra.Get());
}

HRESULT Fluxo::Preencher(IMFSample* amostra, uint64_t numero) {
    ComPtr<IMFMediaBuffer> buffer;
    TENTE(amostra->GetBufferByIndex(0, &buffer));
    ComPtr<IMF2DBuffer2> buffer2d;
    TENTE(buffer.As(&buffer2d));

    BYTE* linha0 = nullptr;
    BYTE* inicio = nullptr;
    LONG passo = 0;
    DWORD tamanho = 0;
    TENTE(buffer2d->Lock2DSize(MF2DBuffer_LockFlags_Write, &linha0, &passo, &inicio, &tamanho));

    const bool nv12 = formato_ == MFVideoFormat_NV12;
    const LONG minimo = nv12 ? kLargura : kLargura * 2;
    const DWORD linhas = nv12 ? kAltura * 3 / 2 : kAltura;
    HRESULT hr = S_OK;
    if (passo < minimo || tamanho < static_cast<DWORD>(passo) * linhas) {
        hr = MF_E_BUFFERTOOSMALL;
    } else {
        const QuadroNv12 destino{linha0, int(passo), linha0 + passo * LONG(kAltura), int(passo), int(kLargura), int(kAltura)};
        const auto copiar = [&](const QuadroNv12& q) {
            if (nv12) copiarNv12(q, destino);
            else nv12ParaYuy2(q, linha0, passo);
        };
        ponte_.AvisarLeitura();
        entregue_ = ponte_.Copiar(copiar);
        if (entregue_ == 0) {
            try {
                rascunho_.resize(ponte::kQuadro);
                const QuadroNv12 q{rascunho_.data(), int(kLargura), rascunho_.data() + kLargura * kAltura,
                                   int(kLargura), int(kLargura), int(kAltura)};
                desenharEspera(q, textoDeEspera(), numero, !ponte_.Aberta() || usuario_.empty());
                copiar(q);
            } catch (...) {
                hr = E_OUTOFMEMORY;
            }
        }
    }
    buffer2d->Unlock2D();
    TENTE(hr);
    DWORD bytes = 0;
    TENTE(buffer2d->GetContiguousLength(&bytes));
    return buffer->SetCurrentLength(bytes);
}

HRESULT Fluxo::Fila(IMFMediaEventQueue** saida) {
    std::lock_guard g(trava_);
    return fila_ ? fila_.CopyTo(saida) : MF_E_SHUTDOWN;
}

STDMETHODIMP Fluxo::BeginGetEvent(IMFAsyncCallback* retorno, IUnknown* estado) {
    ComPtr<IMFMediaEventQueue> f;
    TENTE(Fila(&f));
    return f->BeginGetEvent(retorno, estado);
}

STDMETHODIMP Fluxo::EndGetEvent(IMFAsyncResult* resultado, IMFMediaEvent** evento) {
    ComPtr<IMFMediaEventQueue> f;
    TENTE(Fila(&f));
    return f->EndGetEvent(resultado, evento);
}

STDMETHODIMP Fluxo::GetEvent(DWORD opcoes, IMFMediaEvent** evento) {
    ComPtr<IMFMediaEventQueue> f;
    TENTE(Fila(&f)); // pode bloquear: a trava já foi solta
    return f->GetEvent(opcoes, evento);
}

STDMETHODIMP Fluxo::QueueEvent(MediaEventType tipo, REFGUID ext, HRESULT hr, const PROPVARIANT* valor) {
    ComPtr<IMFMediaEventQueue> f;
    TENTE(Fila(&f));
    return f->QueueEventParamVar(tipo, ext, hr, valor);
}

STDMETHODIMP Fluxo::GetMediaSource(IMFMediaSource** saida) {
    if (!saida) return E_POINTER;
    std::lock_guard g(trava_);
    return fonte_ ? fonte_.CopyTo(saida) : MF_E_SHUTDOWN;
}

STDMETHODIMP Fluxo::GetStreamDescriptor(IMFStreamDescriptor** saida) { return Descritor(saida); }

STDMETHODIMP Fluxo::RequestSample(IUnknown* token) {
    std::lock_guard g(trava_);
    if (!fila_) return MF_E_SHUTDOWN;
    if (estado_ != MF_STREAM_STATE_RUNNING) return MF_E_INVALIDREQUEST;
    if (pedidos_.size() >= size_t(kMaxPedidos)) return MF_E_NOTACCEPTING;
    try {
        pedidos_.emplace_back(token);
    } catch (...) {
        return E_OUTOFMEMORY;
    }
    ReleaseSemaphore(haPedido_, 1, nullptr);
    return S_OK;
}

STDMETHODIMP Fluxo::SetStreamState(MF_STREAM_STATE estado) {
    MF_STREAM_STATE atual;
    TENTE(GetStreamState(&atual));
    if (estado == atual) return S_OK;
    switch (estado) {
    case MF_STREAM_STATE_STOPPED:
        return Parar();
    case MF_STREAM_STATE_PAUSED: {
        std::lock_guard g(trava_);
        if (estado_ != MF_STREAM_STATE_RUNNING) return MF_E_INVALID_STATE_TRANSITION;
        estado_ = MF_STREAM_STATE_PAUSED;
        return S_OK;
    }
    case MF_STREAM_STATE_RUNNING: {
        if (atual == MF_STREAM_STATE_PAUSED) {
            std::lock_guard g(trava_);
            estado_ = MF_STREAM_STATE_RUNNING;
            return S_OK;
        }
        ComPtr<IMFStreamDescriptor> d;
        ComPtr<IMFMediaTypeHandler> h;
        ComPtr<IMFMediaType> t;
        TENTE(Descritor(&d));
        TENTE(d->GetMediaTypeHandler(&h));
        TENTE(h->GetCurrentMediaType(&t));
        return Iniciar(t.Get());
    }
    }
    return E_INVALIDARG;
}

STDMETHODIMP Fluxo::GetStreamState(MF_STREAM_STATE* estado) {
    if (!estado) return E_POINTER;
    std::lock_guard g(trava_);
    if (!fila_) return MF_E_SHUTDOWN;
    *estado = estado_;
    return S_OK;
}
