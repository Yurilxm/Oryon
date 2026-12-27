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

void desenharEspera(const QuadroNv12& q, const uint8_t* texto, uint64_t numeroDoQuadro, bool erro) {
    retangulo(q, 0, 0, q.largura, q.altura, kPreto);
    if (q.largura < kTextoLargura || q.altura < kTextoAltura * 2) return;
    const int x0 = (q.largura - kTextoLargura) / 2;
    const int y0 = (q.altura - kTextoAltura) / 2;
    for (int j = 0; j < kTextoAltura; ++j) {
        uint8_t* linha = q.y + ptrdiff_t(y0 + j) * q.passoY + x0;
        for (int i = 0; i < kTextoLargura; ++i)
            linha[i] = static_cast<uint8_t>(kPreto.y + texto[j * kTextoLargura + i] * (kBranco.y - kPreto.y) / 255);
    }
    constexpr int trilho = 240, ponto = 12;
    const int volta = 2 * (trilho - ponto);
    const int p = static_cast<int>(numeroDoQuadro * 4 % volta);
    retangulo(q, (q.largura - trilho) / 2 + (p < volta / 2 ? p : volta - p), y0 + kTextoAltura + 40, ponto, ponto,
              erro ? kBarras[5] : kBranco);
}

void copiarNv12(const QuadroNv12& o, const QuadroNv12& d) {
    for (int j = 0; j < o.altura; ++j) std::memcpy(d.y + ptrdiff_t(j) * d.passoY, o.y + ptrdiff_t(j) * o.passoY, o.largura);
    for (int j = 0; j < o.altura / 2; ++j)
        std::memcpy(d.uv + ptrdiff_t(j) * d.passoUv, o.uv + ptrdiff_t(j) * o.passoUv, o.largura);
}

namespace {

/// Amostra bilinear de um plano com C bytes por ponto. l, a: origem; dl, da: destino, já de pé.
template <int C>
void ajustarPlano(const uint8_t* o, int passoO, int l, int a, int rotacao, uint8_t* d, int passoD, int dl, int da) {
    const bool deitado = rotacao % 180 != 0;
    // Posição na origem em 16.16: começo + i * porColuna + j * porLinha, pelo centro dos pontos
    const int64_t um = 65536;
    const int64_t ex = um * (deitado ? a : l) / dl, ey = um * (deitado ? l : a) / da;
    const int64_t cx = ex / 2 - um / 2, cy = ey / 2 - um / 2;
    const int64_t maxX = um * (l - 1), maxY = um * (a - 1);
    for (int j = 0; j < da; ++j) {
        uint8_t* linha = d + ptrdiff_t(j) * passoD;
        for (int i = 0; i < dl; ++i) {
            const int64_t u = cx + i * ex, v = cy + j * ey; // na imagem já de pé
            int64_t x = u, y = v;
            if (rotacao == 90) { x = v; y = maxY - u; }
            else if (rotacao == 180) { x = maxX - u; y = maxY - v; }
            else if (rotacao == 270) { x = maxX - v; y = u; }
            x = std::clamp<int64_t>(x, 0, maxX);
            y = std::clamp<int64_t>(y, 0, maxY);
            const int xi = int(x >> 16), yi = int(y >> 16);
            const int fx = int(x & 0xFFFF) >> 8, fy = int(y & 0xFFFF) >> 8;
            const uint8_t* p = o + ptrdiff_t(yi) * passoO + ptrdiff_t(xi) * C;
            const int dx = xi + 1 < l ? C : 0;
            const ptrdiff_t dy = yi + 1 < a ? passoO : 0;
            for (int c = 0; c < C; ++c) {
                const int cima = p[c] * (256 - fx) + p[c + dx] * fx;
                const int baixo = p[c + dy] * (256 - fx) + p[c + dy + dx] * fx;
                linha[i * C + c] = static_cast<uint8_t>((cima * (256 - fy) + baixo * fy + 32768) >> 16);
            }
        }
    }
}

} // namespace

void compor(const QuadroNv12& o, int rotacao, const QuadroNv12& d) {
    const bool deitado = rotacao % 180 != 0;
    const int l = deitado ? o.altura : o.largura, a = deitado ? o.largura : o.altura;
    if (l < 2 || a < 2) return retangulo(d, 0, 0, d.largura, d.altura, kPreto);
    int dl = d.largura, da = d.altura;
    if (int64_t(l) * da > int64_t(a) * dl) da = std::max(2, int(int64_t(dl) * a / l) & ~1);
    else dl = std::max(2, int(int64_t(da) * l / a) & ~1);
    const int x = (d.largura - dl) / 2 & ~1, y = (d.altura - da) / 2 & ~1;
    if (rotacao == 0 && dl == o.largura && da == o.altura && dl == d.largura && da == d.altura) return copiarNv12(o, d);

    retangulo(d, 0, 0, d.largura, y, kPreto);
    retangulo(d, 0, y + da, d.largura, d.altura - y - da, kPreto);
    retangulo(d, 0, y, x, da, kPreto);
    retangulo(d, x + dl, y, d.largura - x - dl, da, kPreto);
    ajustarPlano<1>(o.y, o.passoY, o.largura, o.altura, rotacao, d.y + ptrdiff_t(y) * d.passoY + x, d.passoY, dl, da);
    ajustarPlano<2>(o.uv, o.passoUv, o.largura / 2, o.altura / 2, rotacao, d.uv + ptrdiff_t(y / 2) * d.passoUv + x, d.passoUv,
                    dl / 2, da / 2);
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
