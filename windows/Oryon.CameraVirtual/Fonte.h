#pragma once
#include "Fluxo.h"

/// A câmera em si, carregada pelo serviço Frame Server do Windows.
class Fonte : public RuntimeClass<RuntimeClassFlags<ClassicCom>,
                                  ChainInterfaces<IMFMediaSource2, IMFMediaSourceEx, IMFMediaSource, IMFMediaEventGenerator>,
                                  IMFGetService, IKsControl, IMFSampleAllocatorControl> {
public:
    HRESULT RuntimeClassInitialize(IMFAttributes* doAtivador);

    // IMFMediaEventGenerator
    STDMETHODIMP BeginGetEvent(IMFAsyncCallback* retorno, IUnknown* estado) override;
    STDMETHODIMP EndGetEvent(IMFAsyncResult* resultado, IMFMediaEvent** evento) override;
    STDMETHODIMP GetEvent(DWORD opcoes, IMFMediaEvent** evento) override;
    STDMETHODIMP QueueEvent(MediaEventType tipo, REFGUID ext, HRESULT hr, const PROPVARIANT* valor) override;
    // IMFMediaSource
    STDMETHODIMP GetCharacteristics(DWORD* saida) override;
    STDMETHODIMP CreatePresentationDescriptor(IMFPresentationDescriptor** saida) override;
    STDMETHODIMP Start(IMFPresentationDescriptor* pd, const GUID* formatoTempo, const PROPVARIANT* posicao) override;
    STDMETHODIMP Stop() override;
    STDMETHODIMP Pause() override { return MF_E_INVALID_STATE_TRANSITION; } // câmera ao vivo não pausa
    STDMETHODIMP Shutdown() override;
    // IMFMediaSourceEx
    STDMETHODIMP GetSourceAttributes(IMFAttributes** saida) override;
    STDMETHODIMP GetStreamAttributes(DWORD id, IMFAttributes** saida) override;
    // Quadros em memória comum: a placa de vídeo entra só quando houver ganho medido
    STDMETHODIMP SetD3DManager(IUnknown*) override { return S_OK; }
    // IMFMediaSource2
    STDMETHODIMP SetMediaType(DWORD id, IMFMediaType* tipo) override;
    // IMFGetService
    STDMETHODIMP GetService(REFGUID, REFIID, LPVOID* saida) override;
    // IMFSampleAllocatorControl
    STDMETHODIMP SetDefaultAllocator(DWORD id, IUnknown* alocador) override;
    STDMETHODIMP GetAllocatorUsage(DWORD id, DWORD* entrada, MFSampleAllocatorUsage* uso) override;
    // IKsControl
    STDMETHODIMP KsProperty(PKSPROPERTY, ULONG, LPVOID, ULONG, ULONG*) override { return kConjuntoInexistente; }
    STDMETHODIMP KsMethod(PKSMETHOD, ULONG, LPVOID, ULONG, ULONG*) override { return kConjuntoInexistente; }
    STDMETHODIMP KsEvent(PKSEVENT, ULONG, LPVOID, ULONG, ULONG*) override { return kConjuntoInexistente; }

private:
    HRESULT Fila(IMFMediaEventQueue** saida);

    std::mutex trava_;
    ComPtr<IMFMediaEventQueue> fila_;
    ComPtr<IMFAttributes> atributos_;
    ComPtr<IMFPresentationDescriptor> apresentacao_;
    ComPtr<Fluxo> fluxo_;
    bool anunciado_ = false;
};
