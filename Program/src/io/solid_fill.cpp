#include "solid_fill.hpp"
#include <algorithm>
#include <memory>

namespace Draw {

namespace {

[[nodiscard]] int32_t TilesAcross(int32_t side) noexcept {
    return (side + Tile::SIZE - 1) / Tile::SIZE;
}

// Ladrilho com só os primeiros `cols` x `rows` pixels pintados.
[[nodiscard]] TilePtr SolidTile(int32_t cols, int32_t rows, Color32 color) {
    auto tile = std::make_shared<Tile>();
    for (int32_t y = 0; y < rows; ++y) {
        std::fill_n(tile->Data() + static_cast<size_t>(y) * Tile::SIZE, cols, color);
    }
    return tile;
}

} // namespace

bool HasRoomForSolidFill(const Canvas& canvas, SolidFill kind) {
    size_t tiles = static_cast<size_t>(TilesAcross(canvas.Width())) * static_cast<size_t>(TilesAcross(canvas.Height()));
    if (kind == SolidFill::Visible && tiles > kMaxVisibleSolidFillTiles) {
        return false;
    }
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        tiles += layer->Grid().ActiveTileCount() + layer->MaskGrid().ActiveTileCount();
    }
    return tiles <= kMaxTilesForSolidFill;
}

void FillSolidShared(SparseGrid& grid, int32_t width, int32_t height, Color32 color) {
    if (color.a == 0 || width <= 0 || height <= 0) {
        return;
    }
    const int32_t last_tx = TilesAcross(width) - 1;
    const int32_t last_ty = TilesAcross(height) - 1;
    // A última coluna e a última linha podem ser cortadas pela borda da folha.
    const int32_t last_cols = width - last_tx * Tile::SIZE;
    const int32_t last_rows = height - last_ty * Tile::SIZE;
    const TilePtr inside = SolidTile(Tile::SIZE, Tile::SIZE, color);
    const TilePtr right = SolidTile(last_cols, Tile::SIZE, color);
    const TilePtr bottom = SolidTile(Tile::SIZE, last_rows, color);
    const TilePtr corner = SolidTile(last_cols, last_rows, color);
    for (int32_t ty = 0; ty <= last_ty; ++ty) {
        for (int32_t tx = 0; tx < last_tx; ++tx) {
            grid.SetTile(tx, ty, ty < last_ty ? inside : bottom);
        }
        grid.SetTile(last_tx, ty, ty < last_ty ? right : corner);
    }
}

} // namespace Draw
