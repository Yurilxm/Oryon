#pragma once
#include "Base.h"

#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include "Ponte.h"

/// O único fluxo de vídeo da câmera. Uma thread entrega os quadros no ritmo certo.
class Fluxo : public RuntimeClass<RuntimeClassFlags<ClassicCom>,
                                  ChainInterfaces<IMFMediaStream2, IMFMediaStream, IMFMediaEventGenerator>,
                                  IKsControl> {
public:
    ~Fluxo() override;
    HRESULT RuntimeClassInitialize(IMFMediaSource* fonte, const std::wstring& usuario);

    HRESULT Iniciar(IMFMediaType* tipo);
    HRESULT Parar();
    void Encerrar();
    HRESULT UsarAlocador(IUnknown* alocador);
    HRESULT Atributos(IMFAttributes** saida);
    HRESULT Descritor(IMFStreamDescriptor** saida);

    // IMFMediaEventGenerator
    STDMETHODIMP BeginGetEvent(IMFAsyncCallback* retorno, IUnknown* estado) override;
    STDMETHODIMP EndGetEvent(IMFAsyncResult* resultado, IMFMediaEvent** evento) override;
    STDMETHODIMP GetEvent(DWORD opcoes, IMFMediaEvent** evento) override;
    STDMETHODIMP QueueEvent(MediaEventType tipo, REFGUID ext, HRESULT hr, const PROPVARIANT* valor) override;
    // IMFMediaStream
    STDMETHODIMP GetMediaSource(IMFMediaSource** saida) override;
    STDMETHODIMP GetStreamDescriptor(IMFStreamDescriptor** saida) override;
    STDMETHODIMP RequestSample(IUnknown* token) override;
    // IMFMediaStream2
    STDMETHODIMP SetStreamState(MF_STREAM_STATE estado) override;
    STDMETHODIMP GetStreamState(MF_STREAM_STATE* estado) override;
    // IKsControl
    STDMETHODIMP KsProperty(PKSPROPERTY, ULONG, LPVOID, ULONG, ULONG*) override { return kConjuntoInexistente; }
    STDMETHODIMP KsMethod(PKSMETHOD, ULONG, LPVOID, ULONG, ULONG*) override { return kConjuntoInexistente; }
    STDMETHODIMP KsEvent(PKSEVENT, ULONG, LPVOID, ULONG, ULONG*) override { return kConjuntoInexistente; }

private:
    HRESULT Fila(IMFMediaEventQueue** saida);
    void PararThread();
    void Produzir();
    bool EsperarImagem(HANDLE relogio, LONGLONG ultimaEntrega);
    HRESULT Entregar(IUnknown* token, uint64_t numero);
    HRESULT Preencher(IMFSample* amostra, uint64_t numero);

    std::mutex transicao_; // um iniciar/parar por vez; nunca é pego pela thread
    std::mutex trava_;     // protege os campos abaixo
    ComPtr<IMFMediaSource> fonte_;
    ComPtr<IMFMediaEventQueue> fila_;
    ComPtr<IMFAttributes> atributos_;
    ComPtr<IMFStreamDescriptor> descritor_;
    ComPtr<IMFVideoSampleAllocator> alocador_;
    std::deque<ComPtr<IUnknown>> pedidos_;
    MF_STREAM_STATE estado_ = MF_STREAM_STATE_STOPPED;

    // Só mudam com a thread parada
    std::thread thread_;
    HANDLE parar_ = nullptr;
    HANDLE haPedido_ = nullptr;
    GUID formato_ = MFVideoFormat_NV12;
    std::wstring usuario_;
    ponte::Leitor ponte_;
    uint64_t entregue_ = 0; // último quadro do celular entregue; 0 = tela de espera
    std::vector<uint8_t> rascunho_;
};
