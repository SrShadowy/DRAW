// BrushTileStamper — miolo do carimbo do modo Cor: ladrilho inteiro dentro do carimbo, com a mesma
// tinta e o mesmo alfa em todos os pixels. Separado de brush_tile_stamper.cpp (teto G5).
#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_blend_cache.hpp"

namespace Draw {

bool StampFullInteriorBlended(const DabContext& ctx, const TileWorkItem& work, Color32* tile_data) {
    bool modified = false;
    ConstantAlphaBlender blender(ctx, ctx.dab_alpha, ConstantAlphaFormula::FullTile);

    for (int32_t ly = 0; ly < Tile::SIZE; ++ly) {
        const uint32_t row_seed = DitherRowSeed(work.tile_top + ly, ctx.dab_index);
        Color32* row = tile_data + static_cast<size_t>(ly) * Tile::SIZE;
        for (int32_t lx = 0; lx < Tile::SIZE; ++lx) {
            if (blender.Blend(row[lx], work.tile_left + lx, row_seed)) {
                modified = true;
            }
        }
    }
    return modified;
}

} // namespace Draw
