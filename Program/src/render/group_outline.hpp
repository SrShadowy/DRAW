#pragma once

#include "../core/effects/border_effect.hpp"
#include "../core/tiles/tile.hpp"
#include <cstdint>

namespace Draw {
class Canvas;
}

namespace Draw {

// Aplica o efeito de contorno de grupo a uma região já composta (em RGBA reto) e copia só o
// ladrilho pedido para `out_tile`. `region` inclui uma margem de alguns pixels além do ladrilho,
// então a borda não para na fronteira dele. `tile_x0/tile_y0` são a origem do ladrilho dentro da
// região, em pixels.
// Até onde o contorno de uma pasta alcança a partir da silhueta (largura + antisserrilhado + folga):
// mudar um pixel muda a borda até essa distância dele.
[[nodiscard]] int32_t GroupOutlineReachPx(const BorderEffect& border) noexcept;

// O maior alcance entre as camadas e pastas visíveis com contorno (0 sem nenhuma). Quem recompõe só o trecho
// que mudou tem que crescer esse trecho por ele, ou a borda fica velha (cortada reta) em volta.
[[nodiscard]] int32_t CanvasOutlineReachPx(const Canvas& canvas) noexcept;

void ApplyGroupOutline(const Color32* region, int32_t region_width, int32_t region_height,
                       int32_t tile_x0, int32_t tile_y0,
                       const BorderEffect& border, Color32* out_tile);

} // namespace Draw
