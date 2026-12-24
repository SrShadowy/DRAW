#include "canvas_bucket_handler.hpp"
#include "canvas_overlay_renderer.hpp"
#include "canvas_widget.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// Arrastar: amostra o caminho a cada tantos px (um arraste rápido não pula área estreita).
constexpr double kDragSampleStepPx = 2;
// Laço: distância mínima entre pontos guardados.
constexpr double kLassoMinStepPx = 2;
constexpr char kBucketHistoryName[] = DRAW_UI_TEXT("Draw::UiText", "Balde de Tinta");
constexpr char kShapeHistoryName[] = DRAW_UI_TEXT("Draw::UiText", "Preencher Forma");

double Distance(Vec2 a, Vec2 b) noexcept {
    return std::hypot(b.x - a.x, b.y - a.y);
}

} // namespace

bool CanvasBucketHandler::UsesGesture(const CanvasWidget& w) noexcept {
    return w.bucket_gesture_.active || w.bucket_options_.gesture != BucketGesture::Click;
}

bool CanvasBucketHandler::Press(CanvasWidget& w, Vec2 c_pos) {
    const Layer* layer = w.canvas_ ? w.canvas_->ActiveLayer() : nullptr;
    if (!layer) {
        return true;
    }
    BucketGestureState& g = w.bucket_gesture_;
    g = BucketGestureState{};
    g.active = true;
    g.mode = w.bucket_options_.gesture;
    g.layer_id = layer->Id();
    g.last_pos = c_pos;
    if (CollectsLasso(g.mode)) {
        g.lasso.push_back(c_pos);
        w.update();
        return true;
    }
    g.filled = FillMask(0, 0, w.canvas_->Width(), w.canvas_->Height());
    FillAt(w, c_pos);
    return true;
}

bool CanvasBucketHandler::Move(CanvasWidget& w, Vec2 c_pos) {
    BucketGestureState& g = w.bucket_gesture_;
    if (!g.active) {
        return false;
    }
    if (CollectsLasso(g.mode)) {
        if (Distance(g.lasso.back(), c_pos) >= kLassoMinStepPx) {
            g.lasso.push_back(c_pos);
            w.update();
        }
        return true;
    }
    const double length = Distance(g.last_pos, c_pos);
    const int steps = std::max(1, static_cast<int>(std::ceil(length / kDragSampleStepPx)));
    for (int i = 1; i <= steps; ++i) {
        const double t = static_cast<double>(i) / steps;
        FillAt(w, Vec2(g.last_pos.x + (c_pos.x - g.last_pos.x) * t, g.last_pos.y + (c_pos.y - g.last_pos.y) * t));
    }
    g.last_pos = c_pos;
    return true;
}

bool CanvasBucketHandler::Release(CanvasWidget& w, Vec2 c_pos) {
    BucketGestureState& g = w.bucket_gesture_;
    if (!g.active) {
        return false;
    }
    if (g.mode == BucketGesture::Lasso) {
        g.lasso.push_back(c_pos);
        const RectI dirty = BucketTool::FillLasso(*w.canvas_, g.lasso, w.brush_engine_.ActiveColor(),
                                                  w.bucket_options_, &g.old_tiles);
        if (!dirty.IsEmpty()) {
            w.UpdateCompositeRect(dirty);
        }
    } else if (g.mode == BucketGesture::Shape) {
        // F63: a forma sai sempre com borda suave (borda dura = laço de seleção + Preencher Seleção).
        g.lasso.push_back(c_pos);
        const RectI dirty = BucketTool::FillShape(*w.canvas_, g.lasso, w.brush_engine_.ActiveColor(),
                                                  /*antialias=*/true, &g.old_tiles);
        if (!dirty.IsEmpty()) {
            w.UpdateCompositeRect(dirty);
        }
    } else {
        Move(w, c_pos);
    }
    Finish(w);
    return true;
}

void CanvasBucketHandler::FillAt(CanvasWidget& w, Vec2 c_pos) {
    BucketGestureState& g = w.bucket_gesture_;
    const int32_t x = static_cast<int32_t>(c_pos.x);
    const int32_t y = static_cast<int32_t>(c_pos.y);
    if (g.filled.Get(x, y)) {
        return;
    }
    FillMask region;
    const RectI dirty = BucketTool::Fill(*w.canvas_, x, y, w.brush_engine_.ActiveColor(), w.bucket_options_,
                                         &g.old_tiles, &region);
    if (dirty.IsEmpty()) {
        return;
    }
    g.filled.UnionWith(region);
    w.UpdateCompositeRect(dirty);
    w.update();
    emit w.strokeUpdated();
}

void CanvasBucketHandler::Finish(CanvasWidget& w) {
    BucketGestureState& g = w.bucket_gesture_;
    const Layer* painted = w.canvas_->FindLayerById(g.layer_id);
    const bool changed = !g.old_tiles.empty() && painted != nullptr;
    if (changed) {
        auto tx = w.BeginTransaction(g.mode == BucketGesture::Shape ? kShapeHistoryName : kBucketHistoryName);
        tx.CaptureWrittenTiles(*painted, g.old_tiles);
        tx.Commit();
        w.CoopSubmitTransaction(tx);
        emit w.historyChanged();
    }
    g = BucketGestureState{};
    w.update();
    if (changed) {
        emit w.strokeUpdated();
        emit w.strokeFinished();
    }
}

void CanvasBucketHandler::DrawOverlay(QPainter& painter, const CanvasWidget& w) {
    const BucketGestureState& g = w.bucket_gesture_;
    if (g.active && CollectsLasso(g.mode)) {
        CanvasOverlayRenderer::DrawLassoPreview(painter, g.lasso);
    }
}

} // namespace Draw
