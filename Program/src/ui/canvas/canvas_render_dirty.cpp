#include "canvas_render_handler.hpp"
#include "canvas_widget.hpp"
#include "canvas_overlay_renderer.hpp"
#include "canvas_stroke_handler.hpp"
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
    // F64, camada residente: durante o traço os ladrilhos da camada riscada estão atrasados (ela
    // mora na placa) e recompor agora gravaria no cache a imagem velha. Os ladrilhos sujos ficam
    // guardados; quando o traço termina os pixels voltam e tudo é recomposto de uma vez.
    if (CanvasStrokeHandler::ResidentAccelerator(w) != nullptr) {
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

    int32_t tx_min = 0;
    int32_t tx_max = 0;
    int32_t ty_min = 0;
    int32_t ty_max = 0;
    CanvasOverlayRenderer::GetVisibleTileBounds(w.view_state_, w.size(), w.canvas_->Width(), w.canvas_->Height(),
                                               tx_min, tx_max, ty_min, ty_max);

    std::vector<std::pair<int32_t, int32_t>> visible_dirty;
    std::vector<RectI> visible_rects;
    visible_dirty.reserve(w.pending_dirty_tiles_.Entries().size());
    visible_rects.reserve(w.pending_dirty_tiles_.Entries().size());

    for (const auto& [tile, dirty_rect] : w.pending_dirty_tiles_.Entries()) {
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
    w.pending_dirty_tiles_.Clear();

    if (!visible_dirty.empty()) {
        UpdateCompositeTiles(w, visible_dirty, &visible_rects);
    }
}

} // namespace Draw
