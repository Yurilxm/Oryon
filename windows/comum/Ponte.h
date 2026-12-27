#pragma once
// Memória compartilhada por onde o Oryon.exe entrega o vídeo à câmera virtual.
//
// Quem cria é a câmera, dentro do serviço do Windows: só ele pode criar nomes "Global\", então
// nenhum programa comum consegue se passar por ela. O acesso é do usuário que ligou a câmera e
// das contas de serviço. São três vagas em rodízio, com um número de sequência em cada uma:
// ninguém espera por ninguém, e quem lê percebe se a vaga mudou no meio da cópia.
#include <windows.h>
#include <sddl.h>

#include <atomic>
#include <cstdint>
#include <string>

#include "Imagem.h"
#include "Oryon.h"

namespace ponte {

inline constexpr uint32_t kMarca = 0x4E59524F; // "ORYN"
inline constexpr uint32_t kVagas = 3;
inline constexpr size_t kInicio = 4096;
inline constexpr size_t kQuadro = size_t(kLargura) * kAltura * 3 / 2;
inline constexpr size_t kTamanho = kInicio + kVagas * kQuadro;
inline constexpr int64_t kSegundo = 10'000'000;
// O número é a versão do formato: DLL e programa de versões diferentes não se enxergam
inline constexpr wchar_t kNomeGlobal[] = L"Global\\OryonQuadros1";
inline constexpr wchar_t kNomeLocal[] = L"Local\\OryonQuadros1"; // testes, fora do serviço

struct Vaga {
    std::atomic<uint64_t> sequencia; // ímpar enquanto é escrita; 2 x número do quadro quando pronta
    std::atomic<int64_t> tempo;
};

struct Cabecalho {
    std::atomic<uint32_t> marca;
    uint32_t reservado;
    std::atomic<uint64_t> ultimo;  // número do último quadro pronto; 0 = nenhum
    std::atomic<int64_t> leitura;  // última vez que um app recebeu imagem da câmera
    Vaga vagas[kVagas];
};
static_assert(sizeof(Cabecalho) <= kInicio && std::atomic<uint64_t>::is_always_lock_free);

/// Relógio igual em todos os processos, em unidades de 100 ns.
inline int64_t agora() {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return c.QuadPart / f.QuadPart * kSegundo + c.QuadPart % f.QuadPart * kSegundo / f.QuadPart;
}

class Memoria {
public:
    Memoria() = default;
    Memoria(const Memoria&) = delete;
    Memoria& operator=(const Memoria&) = delete;
    ~Memoria() { Fechar(); }

    void Fechar() {
        if (c_) UnmapViewOfFile(c_);
        if (h_) CloseHandle(h_);
        c_ = nullptr;
        h_ = nullptr;
    }
    bool Aberta() const { return c_ != nullptr; }

protected:
    bool Mapear(HANDLE h) {
        Fechar();
        h_ = h;
        c_ = h ? static_cast<Cabecalho*>(MapViewOfFile(h, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, kTamanho)) : nullptr;
        if (!c_) Fechar();
        return c_ != nullptr;
    }
    QuadroNv12 Quadro(uint32_t vaga) const {
        uint8_t* p = reinterpret_cast<uint8_t*>(c_) + kInicio + vaga * kQuadro;
        return {p, int(kLargura), p + size_t(kLargura) * kAltura, int(kLargura), int(kLargura), int(kAltura)};
    }

    HANDLE h_ = nullptr;
    Cabecalho* c_ = nullptr;
};

/// Lado da câmera. Desconfia do conteúdo: tamanhos são fixos e nada lido vira endereço.
class Leitor : public Memoria {
public:
    /// @param usuario SID de quem pode escrever; sem ele, só os serviços têm acesso
    HRESULT Criar(const std::wstring& usuario) {
        std::wstring regras = L"D:P(A;;GA;;;SY)(A;;GA;;;LS)";
        PSID sid = nullptr;
        if (!usuario.empty()) {
            if (!ConvertStringSidToSidW(usuario.c_str(), &sid)) return HRESULT_FROM_WIN32(GetLastError());
            LocalFree(sid);
            regras += L"(A;;GRGW;;;" + usuario + L")";
        }
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, FALSE};
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(regras.c_str(), SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr))
            return HRESULT_FROM_WIN32(GetLastError());
        HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, DWORD(kTamanho), kNomeGlobal);
        DWORD erro = GetLastError();
        if (!h && erro == ERROR_ACCESS_DENIED) { // fora do serviço
            h = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, DWORD(kTamanho), kNomeLocal);
            erro = GetLastError();
            // Um programa ainda a segura; no serviço, a conta tem acesso total e a criação já a reabre
            if (!h) h = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, kNomeLocal);
        }
        LocalFree(sa.lpSecurityDescriptor);
        if (!h) return HRESULT_FROM_WIN32(erro);
        if (!Mapear(h)) return E_FAIL;
        c_->marca.store(kMarca, std::memory_order_release);
        return S_OK;
    }

    /// Número do último quadro, ou 0 se não há vídeo há mais de um segundo.
    uint64_t Ultimo() const {
        if (!c_) return 0;
        const uint64_t n = c_->ultimo.load(std::memory_order_acquire);
        if (n == 0) return 0;
        const int64_t idade = agora() - c_->vagas[n % kVagas].tempo.load(std::memory_order_relaxed);
        return idade < kSegundo && idade > -kSegundo ? n : 0;
    }

    /// Chama `copiar(quadro)` com a imagem mais nova. Repete se ela mudou no meio.
    /// @return o número do quadro copiado, ou 0
    template <class F>
    uint64_t Copiar(F copiar) {
        uint64_t n = 0;
        for (int i = 0; i < 3; ++i) {
            n = Ultimo();
            if (n == 0) return 0;
            const auto& s = c_->vagas[n % kVagas].sequencia;
            if (s.load(std::memory_order_acquire) != n * 2) continue;
            copiar(Quadro(uint32_t(n % kVagas)));
            std::atomic_thread_fence(std::memory_order_acquire);
            if (s.load(std::memory_order_relaxed) == n * 2) break;
        }
        return n;
    }

    void AvisarLeitura() {
        if (c_) c_->leitura.store(agora(), std::memory_order_relaxed);
    }
};

/// Lado do Oryon.exe. Um só por vez, e uma chamada por vez.
class Escritor : public Memoria {
public:
    explicit Escritor(bool local = false) : nome_(local ? kNomeLocal : kNomeGlobal) {}

    /// Abre se a câmera já criou a memória; ela só existe depois que algum app usa a câmera.
    bool Preparar() {
        if (c_) return true;
        const int64_t t = agora();
        if (t < proxima_) return false;
        proxima_ = t + kSegundo / 4;
        if (!Mapear(OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, nome_))) return false;
        if (c_->marca.load(std::memory_order_acquire) != kMarca) Fechar();
        return c_ != nullptr;
    }

    /// Chama `desenhar(quadro)` em uma vaga que ninguém está lendo e a publica.
    template <class F>
    bool Publicar(F desenhar) {
        if (!Preparar()) return false;
        const uint64_t n = c_->ultimo.load(std::memory_order_relaxed) + 1;
        Vaga& v = c_->vagas[n % kVagas];
        v.sequencia.store(n * 2 - 1, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        desenhar(Quadro(uint32_t(n % kVagas)));
        v.tempo.store(agora(), std::memory_order_relaxed);
        v.sequencia.store(n * 2, std::memory_order_release);
        c_->ultimo.store(n, std::memory_order_release);
        return true;
    }

    /// Algum app recebeu imagem da câmera no último segundo?
    bool EmUso() { return Preparar() && agora() - c_->leitura.load(std::memory_order_relaxed) < kSegundo; }

private:
    const wchar_t* nome_;
    int64_t proxima_ = 0;
};

} // namespace ponte
