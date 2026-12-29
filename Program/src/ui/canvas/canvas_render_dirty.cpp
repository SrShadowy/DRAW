#include "canvas_render_handler.hpp"
#include "canvas_widget.hpp"
#include "canvas_overlay_renderer.hpp"
#include "canvas_stroke_handler.hpp"
#include "../gpu/gpu_dab_accelerator.hpp"
#include "../../core/layers/layer_tree.hpp"
#include "../../render/group_outline.hpp"
#include <vector>

// CanvasRenderHandler: recomposição dos ladrilhos que ficaram sujos desde a última repintura.
// Separado de canvas_render_handler.cpp (teto G5).

namespace Draw {

void CanvasRenderHandler::FlushPendingDirtyTiles(CanvasWidget& w) {
    if (w.pending_dirty_tiles_.Empty()) {
        return;
    }
    // F64, camada residente: o motor diz que os ladrilhos da camada riscada estão atrasados (ela
    // mora na placa); recompor agora gravaria no cache a imagem velha. Os ladrilhos sujos ficam
    // guardados; quando o traço termina os pixels voltam e tudo é recomposto de uma vez.
    if (w.brush_engine_.TilesDeferred()) {
        return;
    }
    if (!w.canvas_) {
        w.pending_dirty_tiles_.Clear();
        return;
    }
    // Contorno de pasta: a borda em volta do que mudou também muda (senão fica velha, cortada reta).
    const RectI grown = w.pending_dirty_tiles_.Grow(CanvasOutlineReachPx(*w.canvas_), w.canvas_->Width(),
                                                    w.canvas_->Height());
    if (!grown.IsEmpty()) {
        w.update(w.MapCanvasRectToScreen(grown));
    }

    RecomposeEntries(w, w.pending_dirty_tiles_.Entries());
    w.pending_dirty_tiles_.Clear();
}

size_t CanvasRenderHandler::RecomposeLanded(CanvasWidget& w, const GpuDabAccelerator& accelerator, size_t limit) {
    if (!w.canvas_ || CanvasOutlineReachPx(*w.canvas_) > 0) {
        return 0;
    }
    const std::map<std::pair<int32_t, int32_t>, RectI> landed = w.pending_dirty_tiles_.Take(
        limit, [&accelerator](int32_t tx, int32_t ty) { return accelerator.IsTileHome(tx, ty); });
    RecomposeEntries(w, landed);
    // A imagem na tela não muda; o quadro serve para a vista pela placa receber estes ladrilhos.
    QRegion region;
    for (const auto& [tile, rect] : landed) {
        const auto [tx, ty] = tile;
        region += w.MapCanvasRectToScreen(RectI(tx * Tile::SIZE, ty * Tile::SIZE, (tx + 1) * Tile::SIZE, (ty + 1) * Tile::SIZE));
    }
    w.update(region.boundingRect());
    return landed.size();
}

void CanvasRenderHandler::RecomposeEntries(CanvasWidget& w,
                                           const std::map<std::pair<int32_t, int32_t>, RectI>& entries) {
    int32_t tx_min = 0;
    int32_t tx_max = 0;
    int32_t ty_min = 0;
    int32_t ty_max = 0;
    CanvasOverlayRenderer::GetVisibleTileBounds(w.view_state_, w.size(), w.canvas_->Width(), w.canvas_->Height(),
                                               tx_min, tx_max, ty_min, ty_max);

    std::vector<std::pair<int32_t, int32_t>> visible_dirty;
    std::vector<RectI> visible_rects;
    visible_dirty.reserve(entries.size());
    visible_rects.reserve(entries.size());

    for (const auto& [tile, dirty_rect] : entries) {
        const auto [tx, ty] = tile;
        if (tx >= tx_min && tx <= tx_max && ty >= ty_min && ty <= ty_max) {
            visible_dirty.push_back({tx, ty});
            visible_rects.push_back(dirty_rect);
            w.offscreen_dirty_tiles_.erase({tx, ty});
        } else {
            w.tile_cache_.erase(MakeTileKey(tx, ty));
            w.offscreen_dirty_tiles_.insert({tx, ty});
        }
    }
    if (!visible_dirty.empty()) {
        UpdateCompositeTiles(w, visible_dirty, &visible_rects);
    }
}

void CanvasRenderHandler::MarkRectDirty(CanvasWidget& w, const RectI& dirty_rect) {
    if (!w.canvas_) {
        return;
    }
    const RectI bounded = dirty_rect.Intersected(RectI(0, 0, w.canvas_->Width(), w.canvas_->Height()));
    if (bounded.IsEmpty()) {
        return;
    }
    std::vector<std::pair<int32_t, int32_t>> tiles;
    std::vector<RectI> rects;
    for (int32_t ty = bounded.y0 / Tile::SIZE; ty <= (bounded.y1 - 1) / Tile::SIZE; ++ty) {
        for (int32_t tx = bounded.x0 / Tile::SIZE; tx <= (bounded.x1 - 1) / Tile::SIZE; ++tx) {
            const RectI tile(tx * Tile::SIZE, ty * Tile::SIZE, (tx + 1) * Tile::SIZE, (ty + 1) * Tile::SIZE);
            tiles.emplace_back(tx, ty);
            rects.push_back(bounded.Intersected(tile));
        }
    }
    w.pending_dirty_tiles_.MarkRects(tiles, rects);
}

} // namespace Draw
