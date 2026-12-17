#pragma once

// Pincel no fio do Draw Coop (uso interno de src/net/): BrushParams do StrokeBegin, validados na
// leitura. Separado de coop_edit_messages.cpp pelo teto de linhas (G5) quando a F17 acrescentou a
// variação de carimbo.

#include "../brush/brush_params.hpp"
#include "../brush/stroke_copy.hpp"
#include "coop_wire.hpp"

#include <cmath>

namespace Draw::Coop {

inline constexpr double kMaxAbsAngle = 1.0e6;

inline bool InUnit(double v) noexcept { return std::isfinite(v) && v >= 0.0 && v <= 1.0; }
inline bool FiniteWithin(double v, double limit) noexcept { return std::isfinite(v) && std::fabs(v) <= limit; }

void WriteParams(Writer& w, const BrushParams& p);
// Leitura completa e validada (faixas de cada campo); custom_tip e tip_frames voltam vazios.
[[nodiscard]] bool ReadParams(Reader& r, BrushParams& p);

// F41f: as cópias da simetria de um traço. Na leitura: no máximo kMaxStrokeCopies, centro dentro
// de `max_center` e coeficientes de giro ou espelho (nenhum passa de 1).
void WriteStrokeCopies(Writer& w, const StrokeCopies& copies);
[[nodiscard]] bool ReadStrokeCopies(Reader& r, StrokeCopies& copies, double max_center);

} // namespace Draw::Coop
