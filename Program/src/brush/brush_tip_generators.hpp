#pragma once

#include "tip_recipe.hpp"
#include <cstdint>
#include <vector>

namespace Draw {

// Máscara (255 = tinta) de lado `recipe.size` para o quadro `frame` (semente = seed + frame).
// Determinística. Fonte Baked devolve vazio.
[[nodiscard]] std::vector<uint8_t> GenerateProceduralTip(const TipRecipe& recipe, int frame = 0);

} // namespace Draw
