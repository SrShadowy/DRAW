// F51 — girar e espelhar o documento inteiro. Cada pixel vai para um lugar exato (sem reamostrar):
// quatro giros de 90° ou dois espelhos iguais devolvem os mesmos pixels.

#include "canvas.hpp"
#include "canvas_grid_ops.hpp"
#include "../linework/linework_rasterizer.hpp"
#include <limits>

namespace Draw {

namespace {

struct PixelPos {
    int32_t x;
    int32_t y;
};

// Para onde vai o pixel (x, y) de uma folha `w`×`h`.
[[nodiscard]] PixelPos MapPixel(int32_t x, int32_t y, CanvasOrientation op, int32_t w, int32_t h) noexcept {
    switch (op) {
    case CanvasOrientation::RotateCw:
        return {h - 1 - y, x};
    case CanvasOrientation::RotateCcw:
        return {y, w - 1 - x};
    case CanvasOrientation::Rotate180:
        return {w - 1 - x, h - 1 - y};
    case CanvasOrientation::FlipHorizontal:
        return {w - 1 - x, y};
    case CanvasOrientation::FlipVertical:
        return {x, h - 1 - y};
    }
    return {x, y};
}

// O mesmo para um ponto contínuo (nós do Linework): a borda da folha vai para a borda oposta.
[[nodiscard]] Vec2 MapPoint(Vec2 p, CanvasOrientation op, double w, double h) noexcept {
    switch (op) {
    case CanvasOrientation::RotateCw:
        return Vec2(h - p.y, p.x);
    case CanvasOrientation::RotateCcw:
        return Vec2(p.y, w - p.x);
    case CanvasOrientation::Rotate180:
        return Vec2(w - p.x, h - p.y);
    case CanvasOrientation::FlipHorizontal:
        return Vec2(w - p.x, p.y);
    case CanvasOrientation::FlipVertical:
        return Vec2(p.x, h - p.y);
    }
    return p;
}

void ReorientSelection(Selection& selection, CanvasOrientation op, int32_t w, int32_t h) {
    if (!selection.HasSelection()) {
        return;
    }
    const RectI bounds = ReorientRect(selection.Bounds(), op, w, h);
    if (selection.Kind() == SelectionKind::Rect) {
        selection.SelectRect(bounds);
        return;
    }
    SparseGrid mask = ReorientGrid(selection.MaskGrid(), op, w, h);
    if (mask.ActiveTileCount() == 0) {
        selection.Clear();
        return;
    }
    selection.SelectMask(std::move(mask), bounds);
}

} // namespace

SparseGrid ReorientGrid(const SparseGrid& grid, CanvasOrientation op, int32_t width, int32_t height) {
    SparseGrid out;
    constexpr int32_t kUnsetTileCoord = std::numeric_limits<int32_t>::min();
    int32_t last_tx = kUnsetTileCoord;
    int32_t last_ty = kUnsetTileCoord;
    Tile* dst_tile = nullptr;

    grid.ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& tile) {
        const int32_t base_x = tx * Tile::SIZE;
        const int32_t base_y = ty * Tile::SIZE;
        const Color32* src = tile.Data();
        for (int32_t py = 0; py < Tile::SIZE; ++py) {
            const int32_t y = base_y + py;
            if (y < 0 || y >= height) {
                continue;
            }
            for (int32_t px = 0; px < Tile::SIZE; ++px) {
                const int32_t x = base_x + px;
                const Color32& c = src[static_cast<size_t>(py) * Tile::SIZE + static_cast<size_t>(px)];
                if (x < 0 || x >= width || c.a == 0) {
                    continue;
                }
                const PixelPos to = MapPixel(x, y, op, width, height);
                const int32_t dtx = to.x >> Tile::COORD_SHIFT;
                const int32_t dty = to.y >> Tile::COORD_SHIFT;
                if (dtx != last_tx || dty != last_ty || !dst_tile) {
                    last_tx = dtx;
                    last_ty = dty;
                    dst_tile = out.GetOrCreateTile(dtx, dty);
                }
                dst_tile->SetPixel(to.x & Tile::COORD_MASK, to.y & Tile::COORD_MASK, c);
                dst_tile->MarkDirty();
            }
        }
    });
    return out;
}

RectI ReorientRect(const RectI& rect, CanvasOrientation op, int32_t width, int32_t height) noexcept {
    switch (op) {
    case CanvasOrientation::RotateCw:
        return RectI(height - rect.y1, rect.x0, height - rect.y0, rect.x1);
    case CanvasOrientation::RotateCcw:
        return RectI(rect.y0, width - rect.x1, rect.y1, width - rect.x0);
    case CanvasOrientation::Rotate180:
        return RectI(width - rect.x1, height - rect.y1, width - rect.x0, height - rect.y0);
    case CanvasOrientation::FlipHorizontal:
        return RectI(width - rect.x1, rect.y0, width - rect.x0, rect.y1);
    case CanvasOrientation::FlipVertical:
        return RectI(rect.x0, height - rect.y1, rect.x1, height - rect.y0);
    }
    return rect;
}

Status Canvas::Reorient(CanvasOrientation op) noexcept {
    const int32_t w = width_;
    const int32_t h = height_;
    const int32_t new_w = SwapsDimensions(op) ? h : w;
    const int32_t new_h = SwapsDimensions(op) ? w : h;

    for (auto& layer : layers_) {
        if (!layer) {
            continue;
        }
        if (LineworkModel* model = layer->Linework()) {
            // O grid de Linework é derivado do modelo: gira os nós e rasteriza de novo.
            model->MapPositions([op, w, h](Vec2 p) { return MapPoint(p, op, w, h); });
            RasterizeLineworkInCanvas(*model, layer->Grid(), new_w, new_h);
        } else {
            layer->Grid() = ReorientGrid(layer->Grid(), op, w, h);
            layer->Grid().PruneEmptyTiles();
        }
        if (layer->HasMask()) {
            layer->MaskGrid() = ReorientGrid(layer->MaskGrid(), op, w, h);
            layer->MaskGrid().PruneEmptyTiles();
        }
        if (layer->WetGrid().ActiveTileCount() > 0) {
            layer->WetGrid() = ReorientGrid(layer->WetGrid(), op, w, h);
            layer->WetGrid().PruneEmptyTiles();
        }
        layer->BumpRevision();
    }

    width_ = new_w;
    height_ = new_h;
    ReorientSelection(selection_, op, w, h);
    return Status::Success;
}

} // namespace Draw
