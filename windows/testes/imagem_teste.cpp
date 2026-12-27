// Imagem de teste: C++ puro, sem câmera nem Windows.
#include <cstdio>
#include <vector>

#include "Imagem.h"

static int erros = 0;
#define CONFERE(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++erros; } } while (0)

struct Tela {
    int l, a, passo;
    std::vector<uint8_t> d;
    Tela(int l, int a, int sobra) : l(l), a(a), passo(l + sobra), d(size_t(passo) * a * 3 / 2, 0xAA) {}
    QuadroNv12 q() { return {d.data(), passo, d.data() + size_t(passo) * a, passo, l, a}; }
};

int main() {
    Tela a(1280, 720, 64), b(1280, 720, 64);
    desenharTeste(a.q(), 0, 0);
    desenharTeste(b.q(), 1, 0);
    CONFERE(a.d != b.d); // o marcador anda a cada quadro
    desenharTeste(b.q(), 0, 10);
    CONFERE(a.d != b.d); // o relógio muda a cada centésimo
    desenharTeste(b.q(), 0, 0);
    CONFERE(a.d == b.d);

    bool sobraIntacta = true, preenchido = true;
    for (int j = 0; j < 720 * 3 / 2; ++j)
        for (int i = 0; i < a.passo; ++i) {
            const uint8_t v = a.d[size_t(j) * a.passo + i];
            if (i >= 1280) sobraIntacta &= v == 0xAA;
            else preenchido &= v != 0xAA;
        }
    CONFERE(sobraIntacta); // não escreve além da linha
    CONFERE(preenchido);

    // Não é simétrica: dá para notar vídeo espelhado
    bool simetrica = true;
    for (int i = 0; i < 640; ++i) simetrica &= a.d[i] == a.d[1279 - i];
    CONFERE(!simetrica);

    // Tamanhos pequenos e tempos extremos não podem sair da memória
    for (int l : {2, 16, 320}) {
        Tela t(l, l, 0);
        desenharTeste(t.q(), UINT64_MAX / 64, UINT64_MAX);
    }

    uint8_t y[] = {1, 2, 3, 4}, uv[] = {5, 6}, saida[8];
    nv12ParaYuy2({y, 2, uv, 2, 2, 2}, saida, 4);
    const uint8_t certo[] = {1, 5, 2, 6, 3, 5, 4, 6};
    for (int i = 0; i < 8; ++i) CONFERE(saida[i] == certo[i]);

    // Giro: o canto superior esquerdo branco vai para o canto certo
    uint8_t gy[] = {235, 16, 16, 16, 16, 16, 16, 16}, guv[] = {128, 128, 128, 128};
    const QuadroNv12 g{gy, 4, guv, 4, 4, 2};
    const struct { int graus, largura, x, y; } giros[] = {{0, 4, 0, 0}, {90, 2, 1, 0}, {180, 4, 3, 1}, {270, 2, 0, 3}};
    for (const auto& c : giros) {
        uint8_t bgra[32] = {};
        nv12ParaBgra(g, bgra, c.largura * 4, c.graus);
        int brancos = 0;
        for (int i = 0; i < 8; ++i) brancos += bgra[i * 4] == 255 && bgra[i * 4 + 3] == 255;
        CONFERE(brancos == 1);
        CONFERE(bgra[(c.y * c.largura + c.x) * 4 + 1] == 255);
    }

    std::puts(erros ? "imagem: FALHOU" : "imagem: ok");
    return erros ? 1 : 0;
}
