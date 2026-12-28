#pragma once
// Imagem de teste em C++ puro, sem Windows: dá para testar sem câmera.
#include <cstdint>

struct QuadroNv12 {
    uint8_t* y;
    int passoY; // bytes por linha
    uint8_t* uv;
    int passoUv;
    int largura; // par
    int altura;  // par
};

/// Barras de cor, um marcador que corre e o tempo em MM:SS:CC.
/// Os números revelam imagem espelhada, congelada ou atrasada na chamada.
void desenharTeste(const QuadroNv12& q, uint64_t numeroDoQuadro, uint64_t milissegundos);

/// Texto da tela de espera: um byte de opacidade por pixel (aguardando.bin).
inline constexpr int kTextoLargura = 640;
inline constexpr int kTextoAltura = 128;

/// Tela de "Aguardando o celular", com um ponto que corre para mostrar que a câmera está viva.
/// O ponto fica vermelho se a câmera não sabe de quem aceitar vídeo.
void desenharEspera(const QuadroNv12& q, const uint8_t* texto, uint64_t numeroDoQuadro, bool erro);

/// Gira (0, 90, 180 ou 270, sentido horário), ajusta ao destino sem distorcer nem cortar e centraliza.
/// O que sobra é preenchido com a própria imagem ampliada, desfocada e mais escura.
void compor(const QuadroNv12& origem, int rotacao, const QuadroNv12& destino);

void copiarNv12(const QuadroNv12& origem, const QuadroNv12& destino);

/// Converte para YUY2, formato que apps antigos costumam pedir.
void nv12ParaYuy2(const QuadroNv12& q, uint8_t* destino, int passo);

/// Converte para BGRA (BT.709, faixa limitada), girando no sentido horário: 0, 90, 180 ou 270.
/// Em 90 e 270 a saída tem largura e altura trocadas.
void nv12ParaBgra(const QuadroNv12& q, uint8_t* destino, int passo, int rotacao);
