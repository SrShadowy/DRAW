#pragma once

#include "big_endian_cursor.hpp"
#include "big_endian_writer.hpp"
#include "../core/effects/border_effect.hpp"

namespace Draw {

// Efeitos de camada do PSD (blocos "lfx2" e "lmfx"). O DRAW só tem um: o contorno por fora, que é o
// "Traçado" (Stroke) do Photoshop na posição Externa.
struct PsdLayerEffects {
    BorderEffect border;          // desligado = não há contorno que o DRAW faça
    bool has_others = false;      // há efeito ligado que o DRAW não faz
};

// false = o bloco não pôde ser interpretado (quem chama decide pelo que consegue ver nele).
[[nodiscard]] bool ReadPsdLayerEffects(BigEndianCursor block, PsdLayerEffects& out);

// O bloco "lfx2" inteiro, com o cabeçalho, para um contorno ligado. O Photoshop só guarda largura inteira
// e borda dura.
void WritePsdBorderEffect(BigEndianWriter& out, const BorderEffect& border);
[[nodiscard]] bool PsdKeepsBorderExactly(const BorderEffect& border) noexcept;

} // namespace Draw
