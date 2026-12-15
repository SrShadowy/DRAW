#include "canvas_render_handler.hpp"
#include "canvas_widget.hpp"
#include "canvas_brush_drag_handler.hpp"
#include "canvas_overlay_renderer.hpp"
#include "canvas_linework_handler.hpp"
#include "canvas_stroke_handler.hpp"
#include "../qt_bridge/renderer_qt_adapter.hpp"
#include "../../core/base/types.hpp"
#include "../../core/layers/layer_tree.hpp"
#include "../../core/tiles/sparse_grid.hpp"
#include "../../render/group_outline.hpp"
#include <QPainter>
#include <QPaintEvent>
#include <algorithm>
#include <chrono>
#include <set>

namespace Draw {

void CanvasRenderHandler::FlushPendingDirtyTiles(CanvasWidget& w) {
    if (w.pending_dirty_tiles_.Empty()) {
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

void CanvasRenderHandler::UpdateOffscreenVisibleTiles(CanvasWidget& w) {
    if (w.offscreen_dirty_tiles_.empty() || !w.canvas_) {
        return;
    }

    int32_t tx_min = 0;
    int32_t tx_max = 0;
    int32_t ty_min = 0;
    int32_t ty_max = 0;
    CanvasOverlayRenderer::GetVisibleTileBounds(w.view_state_, w.size(), w.canvas_->Width(), w.canvas_->Height(),
                                               tx_min, tx_max, ty_min, ty_max);

    std::vector<std::pair<int32_t, int32_t>> now_visible;
    for (auto it = w.offscreen_dirty_tiles_.begin(); it != w.offscreen_dirty_tiles_.end(); ) {
        int32_t tx = it->first;
        int32_t ty = it->second;
        if (tx >= tx_min && tx <= tx_max && ty >= ty_min && ty <= ty_max) {
            now_visible.push_back({tx, ty});
            it = w.offscreen_dirty_tiles_.erase(it);
        } else {
            ++it;
        }
    }

    if (!now_visible.empty()) {
        UpdateCompositeTiles(w, now_visible);
    }
}

void CanvasRenderHandler::UpdateCompositeTiles(
    CanvasWidget& w, const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles,
    const std::vector<RectI>* dirty_rects) {
    if (!w.canvas_ || dirty_tiles.empty()) {
        return;
    }

    std::vector<QImage*> targets;
    targets.reserve(dirty_tiles.size());
    for (const auto& [tx, ty] : dirty_tiles) {
        targets.push_back(&w.tile_cache_[MakeTileKey(tx, ty)]);
    }

    const auto t0 = std::chrono::high_resolution_clock::now();
    const std::vector<uint8_t> has_content =
        CompositeTilesInto(w.renderer_, *w.canvas_, dirty_tiles, targets, dirty_rects);
    const auto t1 = std::chrono::high_resolution_clock::now();
    w.perf_monitor_.RecordCompositeTime(std::chrono::duration<double, std::milli>(t1 - t0).count(), dirty_tiles.size());

    for (size_t i = 0; i < dirty_tiles.size(); ++i) {
        if (has_content[i] == 0) {
            w.tile_cache_.erase(MakeTileKey(dirty_tiles[i].first, dirty_tiles[i].second));
        }
    }

    if (!w.brush_engine_.IsInStroke()) {
        w.viewport_cache_.Invalidate();
    }
}

void CanvasRenderHandler::UpdateCompositeRect(CanvasWidget& w, const RectI& dirty_rect) {
    if (!w.canvas_ || dirty_rect.IsEmpty()) {
        return;
    }
    int32_t min_tx = std::max(0, dirty_rect.x0 / Tile::SIZE);
    int32_t max_tx = std::min((w.canvas_->Width() - 1) / Tile::SIZE, dirty_rect.x1 / Tile::SIZE);
    int32_t min_ty = std::max(0, dirty_rect.y0 / Tile::SIZE);
    int32_t max_ty = std::min((w.canvas_->Height() - 1) / Tile::SIZE, dirty_rect.y1 / Tile::SIZE);

    std::vector<std::pair<int32_t, int32_t>> tiles;
    tiles.reserve(static_cast<size_t>(max_ty - min_ty + 1) * (max_tx - min_tx + 1));
    for (int32_t ty = min_ty; ty <= max_ty; ++ty) {
        for (int32_t tx = min_tx; tx <= max_tx; ++tx) {
            tiles.emplace_back(tx, ty);
        }
    }
    UpdateCompositeTiles(w, tiles);
}

namespace {

std::set<std::pair<int32_t, int32_t>> CollectVisibleActiveTiles(const Canvas& canvas) {
    std::set<std::pair<int32_t, int32_t>> active_tiles;
    for (size_t l = 0; l < canvas.LayerCount(); ++l) {
        const Layer* layer = canvas.GetLayer(l);
        // F38: camada dentro de um grupo oculto (em qualquer profundidade) não tem ladrilho ativo.
        if (!layer || layer->Type() == LayerType::Folder || !IsLayerEffectivelyVisible(canvas, *layer)) {
            continue;
        }
        layer->Grid().ForEachTileConst([&active_tiles](int32_t tx, int32_t ty, const Tile&) {
            active_tiles.emplace(tx, ty);
        });
    }
    // O contorno de pasta pinta em ladrilhos vizinhos sem conteúdo próprio.
    return WithNeighbourTiles(active_tiles, CanvasOutlineReachPx(canvas), canvas.Width(), canvas.Height());
}

bool IsTileVisible(int32_t tx, int32_t ty, int32_t tx_min, int32_t tx_max,
                   int32_t ty_min, int32_t ty_max) noexcept {
    return tx >= tx_min && tx <= tx_max && ty >= ty_min && ty <= ty_max;
}

} // namespace

void CanvasRenderHandler::RecompositeAll(CanvasWidget& w) {
    w.tile_cache_.clear();
    w.offscreen_dirty_tiles_.clear();
    w.renderer_.InvalidateProjectionCaches();
    // O cache de viewport deixa de valer por inteiro: o conjunto de tiles muda
    // (camadas criadas/removidas/ocultas), não só o conteúdo de alguns.
    w.viewport_cache_.Invalidate();
    if (!w.canvas_) {
        return;
    }

    const std::set<std::pair<int32_t, int32_t>> active_tiles = CollectVisibleActiveTiles(*w.canvas_);
    std::vector<std::pair<int32_t, int32_t>> tiles(active_tiles.begin(), active_tiles.end());
    UpdateCompositeTiles(w, tiles);
    w.update();
}

void CanvasRenderHandler::RecompositeAppearance(CanvasWidget& w) {
    // Invalida apenas a imagem de tela; TileProjectionCache permanece intacto e
    // descarta só entradas cuja versão de pilha base mudou (F3).
    w.viewport_cache_.Invalidate();
    if (!w.canvas_) {
        w.tile_cache_.clear();
        w.offscreen_dirty_tiles_.clear();
        w.pending_dirty_tiles_.Clear();
        return;
    }

    int32_t tx_min = 0;
    int32_t tx_max = 0;
    int32_t ty_min = 0;
    int32_t ty_max = 0;
    CanvasOverlayRenderer::GetVisibleTileBounds(
        w.view_state_, w.size(), w.canvas_->Width(), w.canvas_->Height(),
        tx_min, tx_max, ty_min, ty_max);

    const std::set<std::pair<int32_t, int32_t>> active_tiles = CollectVisibleActiveTiles(*w.canvas_);
    std::set<std::pair<int32_t, int32_t>> tiles_to_recomposite;

    for (const auto& [tx, ty] : active_tiles) {
        if (IsTileVisible(tx, ty, tx_min, tx_max, ty_min, ty_max)) {
            tiles_to_recomposite.emplace(tx, ty);
            w.offscreen_dirty_tiles_.erase({tx, ty});
        } else {
            w.tile_cache_.erase(MakeTileKey(tx, ty));
            w.offscreen_dirty_tiles_.insert({tx, ty});
        }
    }

    // Tiles que pertenciam só a uma camada recém-ocultada não aparecem em
    // active_tiles, mas ainda ocupam tile_cache_: recomputa os visíveis (que
    // serão apagados se ficarem vazios) e difere os fora da viewport.
    for (auto it = w.tile_cache_.begin(); it != w.tile_cache_.end(); ) {
        const int32_t tx = SparseGrid::KeyToTileX(it->first);
        const int32_t ty = SparseGrid::KeyToTileY(it->first);
        if (IsTileVisible(tx, ty, tx_min, tx_max, ty_min, ty_max)) {
            tiles_to_recomposite.emplace(tx, ty);
            w.offscreen_dirty_tiles_.erase({tx, ty});
            ++it;
        } else {
            w.offscreen_dirty_tiles_.insert({tx, ty});
            it = w.tile_cache_.erase(it);
        }
    }

    w.pending_dirty_tiles_.Clear();
    if (!tiles_to_recomposite.empty()) {
        std::vector<std::pair<int32_t, int32_t>> dirty(
            tiles_to_recomposite.begin(), tiles_to_recomposite.end());
        UpdateCompositeTiles(w, dirty);
    }
    w.update();
}

void CanvasRenderHandler::Paint(CanvasWidget& w, QPaintEvent* event) {
    const auto t0 = std::chrono::high_resolution_clock::now();
    const QRect widget_rect(0, 0, w.width(), w.height());
    const QRect repaint_rect = event->rect().intersected(widget_rect);
    if (repaint_rect.isEmpty()) {
        return;
    }

    QPainter painter(&w);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    if (!w.canvas_) {
        painter.fillRect(event->rect(), CanvasOverlayRenderer::WorkspaceColor());
        return;
    }

    // 1. Durante o traço de pintura ativo:
    // Renderiza DIRETAMENTE no widget apenas a região suja do dab (Cirurgia A).
    // Jamais reconstrói a imagem da tela inteira durante o traço (0.11 ms vs 15.5 ms).
    if (w.brush_engine_.IsInStroke()) {
        FlushPendingDirtyTiles(w);
        w.viewport_cache_.Invalidate();
        PaintContent(w, painter, repaint_rect);
        DrawOverlays(w, painter);
        const auto t1 = std::chrono::high_resolution_clock::now();
        w.perf_monitor_.RecordPaintTime(std::chrono::duration<double, std::milli>(t1 - t0).count());
        w.perf_monitor_.RecordFrameEnd();
        return;
    }

    // 2. Fora do traço (hover do cursor / repintura):
    // Garante que o cache da viewport esteja atualizado UMA VEZ.
    FlushPendingDirtyTiles(w);
    const bool rebuilt_whole = EnsureViewportCache(w);
    if (rebuilt_whole && event->rect() != widget_rect) {
        painter.setClipRect(widget_rect, Qt::ReplaceClip);
    }

    if (w.viewport_cache_.HasContent()) {
        // Cópia 1:1 ultra-rápida do cache de tela (0.05 ms por frame de hover)
        painter.drawImage(QPoint(0, 0), w.viewport_cache_.Image());
    } else {
        PaintContent(w, painter, repaint_rect);
    }

    const bool is_hud_only = w.perf_monitor_.IsOverlayVisible() &&
                             w.perf_monitor_.IsHudTickInFlight() &&
                             !w.brush_engine_.IsInStroke() &&
                             (repaint_rect == w.perf_monitor_.GetOverlayRect(w.width(), w.height()));
    w.perf_monitor_.ClearHudTickInFlight();

    DrawOverlays(w, painter);
    if (!is_hud_only) {
        const auto t1 = std::chrono::high_resolution_clock::now();
        w.perf_monitor_.RecordPaintTime(std::chrono::duration<double, std::milli>(t1 - t0).count());
        w.perf_monitor_.RecordFrameEnd();
    }
}

bool CanvasRenderHandler::EnsureViewportCache(CanvasWidget& w) {
    if (!w.canvas_ || w.width() <= 0 || w.height() <= 0) {
        return false;
    }

    const QSize logical_size(w.width(), w.height());
    const bool image_recreated = w.viewport_cache_.EnsureImage(logical_size, w.devicePixelRatioF());
    const bool state_changed = image_recreated || !w.viewport_cache_.Matches(
        w.view_state_, logical_size, w.canvas_->Width(), w.canvas_->Height(),
        w.canvas_->PaperColor());
    if (!state_changed) {
        return false;
    }

    QPainter painter(&w.viewport_cache_.Image());
    PaintContent(w, painter, QRect(QPoint(0, 0), logical_size));

    w.viewport_cache_.MarkBuilt(w.view_state_, logical_size,
                                w.canvas_->Width(), w.canvas_->Height(),
                                w.canvas_->PaperColor());
    return true;
}

void CanvasRenderHandler::PaintContent(CanvasWidget& w, QPainter& painter,
                                       const QRect& screen_rect) {
    if (!w.canvas_) {
        return;
    }
    CanvasOverlayRenderer::PaintCanvasContent(painter, w.tile_cache_, *w.canvas_,
                                              w.view_state_,
                                              QSizeF(w.width(), w.height()), screen_rect);
}

void CanvasRenderHandler::DrawOverlays(CanvasWidget& w, QPainter& painter) {
    if (!w.canvas_) {
        return;
    }

    painter.save();
    painter.translate(w.width() * 0.5 + w.view_state_.pan.x,
                      w.height() * 0.5 + w.view_state_.pan.y);
    painter.rotate(RadToDeg(w.view_state_.rotation_rad));
    painter.scale(w.view_state_.zoom, w.view_state_.zoom);
    if (w.view_state_.flip_horizontal) {
        painter.scale(-1.0, 1.0);
    }
    painter.translate(-w.canvas_->Width() * 0.5, -w.canvas_->Height() * 0.5);

    // 1. Overlay Recorte
    if (w.active_tool_id_ == ToolId::Crop && w.crop_tool_.HasSelection()) {
        CanvasOverlayRenderer::DrawCrop(painter, *w.canvas_, w.crop_tool_);
    }
    // 2. Linha do Gradiente
    if (w.active_tool_id_ == ToolId::Gradient && w.is_gradient_dragging_) {
        CanvasOverlayRenderer::DrawGradientLine(painter, w.gradient_start_, w.gradient_end_);
    }
    // 2b. Laço do balde (F23e)
    CanvasBucketHandler::DrawOverlay(painter, w);
    // 3. Seleção Avançada
    CanvasOverlayRenderer::DrawSelection(painter, *w.canvas_, w.selection_tool_, w.active_tool_id_, w.selection_filled_);
    CanvasLineworkHandler::DrawOverlay(painter, w);
    // 4. Transformação Livre (Ctrl+T)
    w.transform_tool_.DrawOverlay(painter, *w.canvas_);
    // 4b. Régua e guias de perspectiva (F41c/F41d)
    CanvasGuideHandler::DrawOverlay(painter, w);
    CanvasSymmetryHandler::DrawOverlay(painter, w);   // F41e
    // 5. Linha Guia de Reta (Shift-Linha estilo SAI 2)
    if (w.ModifierHeld(ModifierFunction::StraightLine) && CanvasStrokeHandler::StraightLineShiftAvailable(w)) {
        CanvasOverlayRenderer::DrawStraightLineGuide(painter, w.last_stroke_point_,
                                                     w.cursor_canvas_pos_);
    }
    // 6. Círculo do Pincel
    if (!w.ModifierHeld(ModifierFunction::Pan) && w.active_tool_id_ != ToolId::Hand &&
        (w.active_tool_id_ == ToolId::Pen || w.active_tool_id_ == ToolId::Brush ||
         w.active_tool_id_ == ToolId::Airbrush || w.active_tool_id_ == ToolId::Water ||
         w.active_tool_id_ == ToolId::Marker || w.active_tool_id_ == ToolId::Eraser ||
         w.active_tool_id_ == ToolId::Blur || w.active_tool_id_ == ToolId::Smudge ||
         IsSelectionBrushTool(w.active_tool_id_))) {
        const BrushParams& brush = w.brush_engine_.Params();
        const bool erases = w.brush_engine_.ActiveColor().a == 0 && ErasesWithTransparentColor(brush.mode);
        CanvasOverlayRenderer::DrawBrushCursor(painter, w.view_state_.zoom,
                                               CanvasBrushDragHandler::RingCenter(w), brush.size, erases);
    }

    const QTransform canvas_to_screen = painter.transform();
    painter.restore();
    CanvasBrushDragHandler::DrawReadout(painter, w);   // F36c: tamanho e densidade ao vivo

    // 7. Previews de tracos e cursores dos participantes do Draw Coop - em coordenadas de tela
    w.coop_strokes_.Draw(painter, canvas_to_screen, w.canvas_.get());
    w.coop_cursors_.Draw(painter, canvas_to_screen, w.canvas_.get());

    // 8. HUD de Performance (F4b) - renderizado em coordenadas de tela
    if (w.perf_monitor_.IsOverlayVisible()) {
        w.perf_monitor_.DrawOverlay(painter, w.width(), w.height(), w.canvas_.get(), &w.renderer_);
    }
}

} // namespace Draw
