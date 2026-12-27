#include "Imagem.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace {

struct Cor { uint8_t y, u, v; };

// BT.709, faixa limitada, 75%
constexpr Cor kBarras[] = {
    {180, 128, 128}, {168, 44, 136}, {145, 147, 44}, {134, 63, 52},
    {63, 193, 204},  {51, 109, 212}, {28, 212, 120},
};
constexpr Cor kPreto{16, 128, 128};
constexpr Cor kBranco{235, 128, 128};

void retangulo(const QuadroNv12& q, int x, int y, int l, int a, Cor c) {
    // Bordas pares: em NV12 cada amostra de cor cobre 2x2 pixels
    const int x0 = std::clamp(x, 0, q.largura) & ~1;
    const int x1 = std::clamp(x + l, 0, q.largura) & ~1;
    const int y0 = std::clamp(y, 0, q.altura) & ~1;
    const int y1 = std::clamp(y + a, 0, q.altura) & ~1;
    if (x1 <= x0) return;
    for (int j = y0; j < y1; ++j) std::memset(q.y + j * q.passoY + x0, c.y, x1 - x0);
    for (int j = y0 / 2; j < y1 / 2; ++j) {
        uint8_t* linha = q.uv + j * q.passoUv;
        for (int i = x0; i < x1; i += 2) {
            linha[i] = c.u;
            linha[i + 1] = c.v;
        }
    }
}

// Sete segmentos: bit 0 = topo, em sentido horário, bit 6 = meio
constexpr uint8_t kDigitos[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};

void digito(const QuadroNv12& q, int n, int x, int y, int l, int a, int e) {
    const uint8_t s = kDigitos[n];
    const int m = a / 2;
    if (s & 0x01) retangulo(q, x, y, l, e, kBranco);
    if (s & 0x02) retangulo(q, x + l - e, y, e, m, kBranco);
    if (s & 0x04) retangulo(q, x + l - e, y + m, e, a - m, kBranco);
    if (s & 0x08) retangulo(q, x, y + a - e, l, e, kBranco);
    if (s & 0x10) retangulo(q, x, y + m, e, a - m, kBranco);
    if (s & 0x20) retangulo(q, x, y, e, m, kBranco);
    if (s & 0x40) retangulo(q, x, y + m - e / 2, l, e, kBranco);
}

} // namespace

void desenharTeste(const QuadroNv12& q, uint64_t numeroDoQuadro, uint64_t ms) {
    for (int i = 0; i < 7; ++i) {
        const int x = q.largura * i / 7 & ~1;
        const int fim = i == 6 ? q.largura : q.largura * (i + 1) / 7 & ~1;
        retangulo(q, x, 0, fim - x, q.altura, kBarras[i]);
    }

    // Marcador: atravessa a tela em cerca de 4 s a 30 fps
    const int lado = q.altura / 9;
    const int faixaY = q.altura * 5 / 6;
    retangulo(q, 0, faixaY, q.largura, lado, kPreto);
    const int curso = std::max(1, q.largura - lado);
    const int passo = std::max(2, q.largura / 120);
    retangulo(q, static_cast<int>(numeroDoQuadro * passo % curso), faixaY, lado, lado, kBranco);

    // Relógio, cabe em 11 colunas
    const int u = q.largura / 16;
    const int alt = q.altura / 4;
    const int topo = q.altura / 3;
    const int esp = std::max(2, u / 6);
    const uint64_t cent = ms / 10;
    const int d[] = {int(cent / 60000 % 6), int(cent / 6000 % 10), int(cent / 1000 % 6),
                     int(cent / 100 % 10),  int(cent / 10 % 10),   int(cent % 10)};
    int x = (q.largura - 11 * u) / 2;
    retangulo(q, x - u / 2, topo - u / 2, 12 * u, alt + u, kPreto);
    for (int i = 0; i < 6; ++i) {
        digito(q, d[i], x, topo, u, alt, esp);
        x += u + u / 2;
        if (i == 1 || i == 3) {
            retangulo(q, x, topo + alt / 3 - esp, esp * 2, esp * 2, kBranco);
            retangulo(q, x, topo + alt * 2 / 3 - esp, esp * 2, esp * 2, kBranco);
            x += u;
        }
    }
}

void nv12ParaYuy2(const QuadroNv12& q, uint8_t* destino, int passo) {
    for (int j = 0; j < q.altura; ++j) {
        const uint8_t* y = q.y + j * q.passoY;
        const uint8_t* uv = q.uv + (j / 2) * q.passoUv;
        uint8_t* d = destino + j * passo;
        for (int i = 0; i < q.largura; i += 2) {
            d[2 * i] = y[i];
            d[2 * i + 1] = uv[i];
            d[2 * i + 2] = y[i + 1];
            d[2 * i + 3] = uv[i + 1];
        }
    }
}

void nv12ParaBgra(const QuadroNv12& q, uint8_t* destino, int passo, int rotacao) {
    // Endereço de saída = origem + i * porColuna + j * porLinha
    uint8_t* origem = destino;
    ptrdiff_t porColuna = 4, porLinha = passo;
    if (rotacao == 90) {
        origem = destino + ptrdiff_t(q.altura - 1) * 4;
        porColuna = passo;
        porLinha = -4;
    } else if (rotacao == 180) {
        origem = destino + ptrdiff_t(q.altura - 1) * passo + ptrdiff_t(q.largura - 1) * 4;
        porColuna = -4;
        porLinha = -ptrdiff_t(passo);
    } else if (rotacao == 270) {
        origem = destino + ptrdiff_t(q.largura - 1) * passo;
        porColuna = -ptrdiff_t(passo);
        porLinha = 4;
    }
    const auto limitar = [](int v) { return static_cast<uint8_t>(std::clamp(v >> 8, 0, 255)); };
    for (int j = 0; j < q.altura; ++j) {
        const uint8_t* y = q.y + ptrdiff_t(j) * q.passoY;
        const uint8_t* uv = q.uv + ptrdiff_t(j / 2) * q.passoUv;
        uint8_t* d = origem + j * porLinha;
        for (int i = 0; i < q.largura; i += 2) {
            const int u = uv[i] - 128, v = uv[i + 1] - 128;
            const int r = 459 * v + 128, g = -55 * u - 136 * v + 128, b = 541 * u + 128;
            for (int k = 0; k < 2; ++k, d += porColuna) {
                const int l = 298 * (y[i + k] - 16);
                d[0] = limitar(l + b);
                d[1] = limitar(l + g);
                d[2] = limitar(l + r);
                d[3] = 255;
            }
        }
    }
}
