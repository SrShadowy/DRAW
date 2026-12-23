#pragma once

#include "../../core/base/types.hpp"

namespace Draw {

// Cor em CIE L*a*b*: L de 0 (preto) a 100 (branco), a do verde ao magenta, b do azul ao amarelo.
struct LabColor {
    double l = 0;
    double a = 0;
    double b = 0;
};

// Ida e volta entre sRGB e Lab com o branco D50, o mesmo do Photoshop: os números batem com os de lá.
[[nodiscard]] LabColor LabFromColor(Color32 color) noexcept;

// O Lab alcança cores que a tela não mostra: nelas cada canal fica preso em 0–255 (a mais próxima
// por canal). O alfa sai sempre cheio.
[[nodiscard]] Color32 ColorFromLab(const LabColor& lab) noexcept;

} // namespace Draw
