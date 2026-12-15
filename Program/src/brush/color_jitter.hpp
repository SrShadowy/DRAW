#pragma once

#include "../core/base/types.hpp"

namespace Draw {

// Editor de pincel, bloco 4 — variação de cor: desloca matiz (graus), saturação e brilho (V do HSV,
// em fração) da cor base. Alfa fica. Determinístico (só contas sobre os valores dados).
[[nodiscard]] Color32 JitterColor(Color32 base, double hue_deg, double saturation, double value) noexcept;

} // namespace Draw
