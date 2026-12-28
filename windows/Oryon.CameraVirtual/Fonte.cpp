#include "Fonte.h"

HRESULT Fonte::RuntimeClassInitialize(IMFAttributes* doAtivador) {
    TENTE(MFCreateAttributes(&atributos_, 4));
    if (doAtivador) TENTE(doAtivador->CopyAllItems(atributos_.Get()));

    ComPtr<IMFSensorProfileCollection> perfis;
    ComPtr<IMFSensorProfile> perfil;
    TENTE(MFCreateSensorProfileCollection(&perfis));
    TENTE(MFCreateSensorProfile(KSCAMERAPROFILE_Legacy, 0, nullptr, &perfil));
    TENTE(perfil->AddProfileFilter(0, L"((RES==;FRT<=30,1;SUT==))"));
    TENTE(perfis->AddProfile(perfil.Get()));
    TENTE(atributos_->SetUnknown(MF_DEVICEMFT_SENSORPROFILE_COLLECTION, perfis.Get()));

    TENTE(MFCreateEventQueue(&fila_));
    std::wstring usuario;
    wchar_t* sid = nullptr;
    UINT32 n = 0;
    if (SUCCEEDED(atributos_->GetAllocatedString(ORYON_USUARIO, &sid, &n))) {
        usuario.assign(sid, n);
        CoTaskMemFree(sid);
    }
    TENTE(Microsoft::WRL::MakeAndInitialize<Fluxo>(&fluxo_, this, usuario));
    ComPtr<IMFStreamDescriptor> sd;
    TENTE(fluxo_->Descritor(&sd));
    IMFStreamDescriptor* descritores[] = {sd.Get()};
    TENTE(MFCreatePresentationDescriptor(1, descritores, &apresentacao_));
    return apresentacao_->SelectStream(0);
}

HRESULT Fonte::Fila(IMFMediaEventQueue** saida) {
    std::lock_guard g(trava_);
    return fila_ ? fila_.CopyTo(saida) : MF_E_SHUTDOWN;
}

STDMETHODIMP Fonte::BeginGetEvent(IMFAsyncCallback* retorno, IUnknown* estado) {
    ComPtr<IMFMediaEventQueue> f;
    TENTE(Fila(&f));
    return f->BeginGetEvent(retorno, estado);
}

STDMETHODIMP Fonte::EndGetEvent(IMFAsyncResult* resultado, IMFMediaEvent** evento) {
    ComPtr<IMFMediaEventQueue> f;
    TENTE(Fila(&f));
    return f->EndGetEvent(resultado, evento);
}

STDMETHODIMP Fonte::GetEvent(DWORD opcoes, IMFMediaEvent** evento) {
    ComPtr<IMFMediaEventQueue> f;
    TENTE(Fila(&f));
    return f->GetEvent(opcoes, evento);
}

STDMETHODIMP Fonte::QueueEvent(MediaEventType tipo, REFGUID ext, HRESULT hr, const PROPVARIANT* valor) {
    ComPtr<IMFMediaEventQueue> f;
    TENTE(Fila(&f));
    return f->QueueEventParamVar(tipo, ext, hr, valor);
}

STDMETHODIMP Fonte::GetCharacteristics(DWORD* saida) {
    if (!saida) return E_POINTER;
    std::lock_guard g(trava_);
    if (!fila_) return MF_E_SHUTDOWN;
    *saida = MFMEDIASOURCE_IS_LIVE;
    return S_OK;
}

STDMETHODIMP Fonte::CreatePresentationDescriptor(IMFPresentationDescriptor** saida) {
    if (!saida) return E_POINTER;
    std::lock_guard g(trava_);
    return apresentacao_ ? apresentacao_->Clone(saida) : MF_E_SHUTDOWN;
}

STDMETHODIMP Fonte::Start(IMFPresentationDescriptor* pd, const GUID* formatoTempo, const PROPVARIANT* posicao) {
    if (!pd || !posicao) return E_POINTER;
    if (formatoTempo && *formatoTempo != GUID_NULL) return MF_E_UNSUPPORTED_TIME_FORMAT;

    DWORD quantos = 0;
    TENTE(pd->GetStreamDescriptorCount(&quantos));
    if (quantos != 1) return E_INVALIDARG;
    BOOL escolhido = FALSE;
    ComPtr<IMFStreamDescriptor> sd;
    TENTE(pd->GetStreamDescriptorByIndex(0, &escolhido, &sd));

    std::lock_guard g(trava_);
    if (!fila_) return MF_E_SHUTDOWN;
    if (escolhido) {
        ComPtr<IMFMediaTypeHandler> tratador;
        ComPtr<IMFMediaType> tipo;
        TENTE(sd->GetMediaTypeHandler(&tratador));
        TENTE(tratador->GetCurrentMediaType(&tipo));
        ComPtr<IUnknown> fluxo;
        TENTE(fluxo_.As(&fluxo));
        TENTE(fila_->QueueEventParamUnk(anunciado_ ? MEUpdatedStream : MENewStream, GUID_NULL, S_OK, fluxo.Get()));
        anunciado_ = true;
        TENTE(fluxo_->Iniciar(tipo.Get()));
    } else {
        TENTE(fluxo_->Parar());
    }
    PROPVARIANT agora{};
    agora.vt = VT_I8;
    agora.hVal.QuadPart = MFGetSystemTime();
    return fila_->QueueEventParamVar(MESourceStarted, GUID_NULL, S_OK, &agora);
}

STDMETHODIMP Fonte::Stop() {
    std::lock_guard g(trava_);
    if (!fila_) return MF_E_SHUTDOWN;
    TENTE(fluxo_->Parar());
    return fila_->QueueEventParamVar(MESourceStopped, GUID_NULL, S_OK, nullptr);
}

STDMETHODIMP Fonte::Shutdown() {
    std::lock_guard g(trava_);
    if (!fila_) return MF_E_SHUTDOWN;
    fluxo_->Encerrar();
    fila_->Shutdown();
    fila_.Reset();
    fluxo_.Reset();
    apresentacao_.Reset();
    return S_OK;
}

STDMETHODIMP Fonte::GetSourceAttributes(IMFAttributes** saida) {
    if (!saida) return E_POINTER;
    std::lock_guard g(trava_);
    return fila_ ? atributos_.CopyTo(saida) : MF_E_SHUTDOWN;
}

STDMETHODIMP Fonte::GetStreamAttributes(DWORD id, IMFAttributes** saida) {
    std::lock_guard g(trava_);
    if (!fluxo_) return MF_E_SHUTDOWN;
    return id == 0 ? fluxo_->Atributos(saida) : MF_E_INVALIDSTREAMNUMBER;
}

STDMETHODIMP Fonte::SetMediaType(DWORD id, IMFMediaType* tipo) {
    if (!tipo) return E_POINTER;
    if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
    std::lock_guard g(trava_);
    if (!fluxo_) return MF_E_SHUTDOWN;
    ComPtr<IMFStreamDescriptor> sd;
    ComPtr<IMFMediaTypeHandler> tratador;
    TENTE(fluxo_->Descritor(&sd));
    TENTE(sd->GetMediaTypeHandler(&tratador));
    return tratador->SetCurrentMediaType(tipo);
}

STDMETHODIMP Fonte::GetService(REFGUID, REFIID, LPVOID* saida) {
    if (!saida) return E_POINTER;
    *saida = nullptr;
    return MF_E_UNSUPPORTED_SERVICE;
}

STDMETHODIMP Fonte::SetDefaultAllocator(DWORD id, IUnknown* alocador) {
    std::lock_guard g(trava_);
    if (!fluxo_) return MF_E_SHUTDOWN;
    return id == 0 ? fluxo_->UsarAlocador(alocador) : MF_E_INVALIDSTREAMNUMBER;
}

STDMETHODIMP Fonte::GetAllocatorUsage(DWORD id, DWORD* entrada, MFSampleAllocatorUsage* uso) {
    if (!entrada || !uso) return E_POINTER;
    if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
    *entrada = id;
    *uso = MFSampleAllocatorUsage_UsesProvidedAllocator;
    return S_OK;
}
