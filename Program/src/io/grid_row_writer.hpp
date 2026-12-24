#pragma once

#include "../core/tiles/sparse_grid.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace Draw {

// Escreve os pixels [x0, x1) da linha y (coordenadas do canvas, já recortadas ao canvas) ladrilho a
// ladrilho: um acesso à grade por trecho, não por pixel. `pixel_at(x)` dá a cor de cada x. O
// ladrilho só é criado quando o trecho tem algum alfa; trecho todo transparente só sobrescreve
// ladrilho que já existe (o mesmo resultado do SetPixel que ficava aqui).
template <typename PixelAt>
void WriteGridRow(SparseGrid& grid, int32_t y, int32_t x0, int32_t x1, PixelAt&& pixel_at) {
    const int32_t ty = y >> Tile::COORD_SHIFT;
    const int32_t py = y - ty * Tile::SIZE;
    std::array<Color32, Tile::SIZE> segment;
    for (int32_t x = x0; x < x1;) {
        const int32_t tx = x >> Tile::COORD_SHIFT;
        const int32_t tile_x0 = tx * Tile::SIZE;
        const int32_t seg_end = std::min(x1, tile_x0 + Tile::SIZE);
        const int32_t count = seg_end - x;
        bool any_alpha = false;
        for (int32_t i = 0; i < count; ++i) {
            segment[static_cast<size_t>(i)] = pixel_at(x + i);
            any_alpha = any_alpha || segment[static_cast<size_t>(i)].a != 0;
        }
        Tile* tile = any_alpha ? grid.GetOrCreateTile(tx, ty) : grid.GetTile(tx, ty);
        if (tile) {
            Color32* dst = tile->Data() + static_cast<size_t>(py) * Tile::SIZE + (x - tile_x0);
            std::copy_n(segment.data(), count, dst);
            tile->MarkDirty();
        }
        x = seg_end;
    }
}

} // namespace Draw
