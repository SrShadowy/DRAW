#pragma once

#include "big_endian_cursor.hpp"
#include "../core/effects/border_effect.hpp"
#include <cstdint>

namespace Draw {

// O que o bloco adicional de uma camada do PSD diz que ela tem e o DRAW não faz: nome para mostrar a
// quem abriu ("camada de ajuste", "efeitos de camada"), ou nullptr. Efeitos desligados não contam. O
// traçado externo, que o DRAW faz, sai em `border`.
[[nodiscard]] const char* PsdUnsupportedFeature(const uint8_t key[4], BigEndianCursor block, BorderEffect& border);

// Descritor de efeitos do Photoshop (também o .asl do Krita): algum efeito está ligado?
[[nodiscard]] bool HasEnabledEffect(BigEndianCursor block) noexcept;

} // namespace Draw
