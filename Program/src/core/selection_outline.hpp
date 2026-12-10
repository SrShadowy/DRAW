#pragma once

#include "selection.hpp"
#include <vector>

namespace Draw {

// Segmento de borda entre pixel selecionado e não selecionado, em coordenadas de canto de pixel.
// Sempre horizontal (y0 == y1) ou vertical (x0 == x1); trechos colineares contíguos já vêm unidos.
struct OutlineSegment {
    int32_t x0 = 0;
    int32_t y0 = 0;
    int32_t x1 = 0;
    int32_t y1 = 0;
};

struct OutlinePoint {
    int32_t x = 0;
    int32_t y = 0;
};

// Contorno da seleção ("formigas marchando"). Custo O(área de Bounds()); chamar só quando
// Selection::Revision() mudar.
[[nodiscard]] std::vector<OutlineSegment> BuildSelectionOutline(const Selection& sel);

// Mesmos segmentos encadeados em polilinhas fechadas (o tracejado corre contínuo nas diagonais).
[[nodiscard]] std::vector<std::vector<OutlinePoint>> BuildSelectionContours(const Selection& sel);

} // namespace Draw
