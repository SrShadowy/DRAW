#pragma once

#include "../core/border_effect.hpp"
#include "../core/tile.hpp"
#include <cstdint>

namespace Draw {

// Aplica o efeito de contorno de grupo a uma região já composta (em RGBA reto) e copia só o
// ladrilho pedido para `out_tile`. `region` inclui uma margem de alguns pixels além do ladrilho,
// então a borda não para na fronteira dele. `tile_x0/tile_y0` são a origem do ladrilho dentro da
// região, em pixels.
void ApplyGroupOutline(const Color32* region, int32_t region_width, int32_t region_height,
                       int32_t tile_x0, int32_t tile_y0,
                       const BorderEffect& border, Color32* out_tile);

} // namespace Draw
