#pragma once

#include "selection.hpp"
#include <vector>

namespace Draw {

// Menor espessura do traço de seleção: garante ao menos o pixel sob a ponta.
inline constexpr double kMinSelectionStrokeDiameterPx = 1;

// Seleção com a forma de um traço de espessura fixa e borda dura (caneta e borracha de seleção):
// entram os pixels cujo centro fica a até meio `diameter_px` do caminho `points`. Um ponto só vira
// um disco. Limitada ao canvas; caminho vazio ou todo fora do canvas = sem seleção.
[[nodiscard]] Selection SelectionFromStroke(const std::vector<Vec2>& points, double diameter_px,
                                            int32_t canvas_w, int32_t canvas_h);

} // namespace Draw
