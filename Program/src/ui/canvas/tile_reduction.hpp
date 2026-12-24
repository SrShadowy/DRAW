#pragma once

#include <cstdint>

namespace Draw {

// Ladrilho composto reduzido para a vista pela placa: com a folha afastada, a placa só lê os níveis
// pequenos da textura, e enviar o ladrilho inteiro era mover muito mais pixels do que ela usa.
//
// `reduction` = quantas vezes o lado é dividido por 2 (0 = tamanho cheio). O máximo é 2 por medição: com 3
// soltar o traço não fica mais rápido, e aproximar o zoom de 12% para 13% reenviava a folha toda (24 ms).
inline constexpr int kMaxTileReduction = 2;

[[nodiscard]] constexpr int ReducedTileSide(int side, int reduction) noexcept { return side >> reduction; }

// A maior redução que não muda a imagem: a placa escolhe o nível pelo tamanho do pixel da folha na
// tela, e em `scale` (pixels físicos por pixel da folha) até 1/2 o nível cheio já não é lido, até 1/4
// nem o seguinte, e assim por diante.
[[nodiscard]] int TileReductionForScale(double scale) noexcept;

// Média de 2×2, `reduction` vezes (pelo menos 1), de `side`×`side` pixels pré-multiplicados de 8 bits por
// canal. `out` tem ReducedTileSide² pixels. É a mesma conta dos níveis reduzidos da placa.
void ReduceTile(const uint32_t* pixels, int side, int reduction, uint32_t* out);

} // namespace Draw
