// Imagem de teste: C++ puro, sem câmera nem Windows.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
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

    // Composição: em pé vira faixa central de 404x720 sobre fundo escurecido; o canto branco cai no lugar certo
    Tela o(1280, 720, 32), d(1280, 720, 64);
    const Tela fundo = [] { Tela t(1280, 720, 32); std::fill(t.d.begin(), t.d.end(), uint8_t(128)); return t; }();
    const struct { int graus, x0, x1, bx, by; } casos[] = {
        {0, 0, 1280, 0, 0}, {90, 438, 842, 841, 0}, {180, 0, 1280, 1279, 719}, {270, 438, 842, 438, 719}};
    for (const auto& c : casos) {
        o.d = fundo.d;
        for (int j = 0; j < 80; ++j) for (int i = 0; i < 80; ++i) o.d[size_t(j) * o.passo + i] = 235;
        std::fill(d.d.begin(), d.d.end(), uint8_t(0xAA));
        compor(o.q(), c.graus, d.q());
        const auto luz = [&](int x, int l) { return d.d[size_t(l) * d.passo + x]; };
        CONFERE(luz(c.bx, c.by) == 235);
        CONFERE(luz(640, 360) == 128);
        CONFERE(c.x0 == 0 || (std::abs(luz(c.x0 - 1, 360) - 79) <= 1 && std::abs(luz(c.x1, 360) - 79) <= 1 && luz(0, 0) != 0xAA && luz(1279, 719) != 0xAA && luz(c.x0, 360) == 128 && luz(c.x1 - 1, 360) == 128));
        CONFERE(d.d[1280] == 0xAA);
    }
    for (int graus = 0; graus < 360; graus += 90) {
        const auto antes = std::chrono::steady_clock::now();
        for (int n = 0; n < 20; ++n) compor(o.q(), graus, d.q());
        std::printf("compor %d graus: %.1f ms\n", graus,
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - antes).count() / 20);
    }
    Tela p(1920, 1080, 0), m(4, 3 * 2, 0); // outros tamanhos de câmera
    std::fill(p.d.begin(), p.d.end(), uint8_t(100));
    std::fill(m.d.begin(), m.d.end(), uint8_t(100));
    compor(p.q(), 0, d.q());
    CONFERE(d.d[0] == 100);
    for (int graus = 0; graus < 360; graus += 90) compor(m.q(), graus, d.q());

    const std::vector<uint8_t> texto(size_t(kTextoLargura) * kTextoAltura, 255);
    desenharEspera(o.q(), texto.data(), 0, false);
    desenharEspera(d.q(), texto.data(), 0, false);
    CONFERE(o.d[size_t(360) * o.passo + 640] == 235 && o.d[0] == 16);
    const auto antes = o.d;
    desenharEspera(o.q(), texto.data(), 1, false);
    CONFERE(antes != o.d); // o ponto anda

    std::puts(erros ? "imagem: FALHOU" : "imagem: ok");
    return erros ? 1 : 0;
}
