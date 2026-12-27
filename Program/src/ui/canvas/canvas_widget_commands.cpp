#include "canvas_memory_guard.hpp"
#include "canvas_widget.hpp"
#include "canvas_linework_handler.hpp"
#include "canvas_overlay_renderer.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_selection_handler.hpp"
#include "canvas_navigation_handler.hpp"
#include "canvas_render_handler.hpp"
#include "../../core/base/types.hpp"
#include "../common/ui_text.hpp"

namespace Draw {

namespace {

constexpr float kCanvasRotateStepDegrees = 15.0f;

} // namespace

void CanvasWidget::UpdateCursorShape() {
    CanvasNavigationHandler::UpdateCursorShape(*this);
    CanvasEyedropperHandler::RefreshLoupe(*this);
}

void CanvasWidget::ExecuteCrop() {
    if (CoopBlocksEdit(UiText::tr("Recortar o canvas"))) {
        return;
    }
    CanvasSelectionHandler::ExecuteCrop(*this);
}

void CanvasWidget::InvertSelection() {
    CanvasSelectionHandler::InvertSelection(*this);
}

void CanvasWidget::SetGrayscaleView(bool on) {
    if (view_state_.IsGrayscaleView() == on) {
        return;
    }
    view_state_.SetGrayscaleView(on);
    NotifyViewportChanged();
    update();
}

void CanvasWidget::ClearSelection() {
    if (!CoopCanEditActive()) {
        return;
    }
    CanvasSelectionHandler::ClearSelection(*this);
}

void CanvasWidget::FillSelection() {
    if (!CoopCanEditActive()) {
        return;
    }
    CanvasSelectionHandler::FillSelection(*this);
}

void CanvasWidget::StartTransform() {
    if (!CoopCanMoveActive()) {
        return;
    }
    CanvasSelectionHandler::StartTransform(*this);
}

void CanvasWidget::StartPastedTransform(int layer_id) {
    if (CoopBlocksEdit(UiText::tr("Colar"))) {
        return;
    }
    CanvasSelectionHandler::StartPastedTransform(*this, layer_id);
}

void CanvasWidget::ConfirmTransform() {
    CanvasSelectionHandler::ConfirmTransform(*this);
}

void CanvasWidget::CancelTransform() {
    CanvasSelectionHandler::CancelTransform(*this);
}

void CanvasWidget::MoveActiveLayer(int32_t dx, int32_t dy) {
    if (!CoopCanMoveActive()) {
        return;
    }
    CanvasSelectionHandler::MoveActiveLayer(*this, dx, dy);
}

void CanvasWidget::Copy() {
    CanvasSelectionHandler::Copy(*this);
}

void CanvasWidget::Cut() {
    CanvasSelectionHandler::Cut(*this);
}

void CanvasWidget::Paste() {
    CanvasSelectionHandler::Paste(*this);
}

void CanvasWidget::ApplyHistorySteps(int steps) {
    if (!canvas_) {
        return;
    }
    const int old_w = canvas_->Width();
    const int old_h = canvas_->Height();
    int applied = 0;
    while (applied < std::abs(steps) && (steps < 0 ? History().Undo(*canvas_) : History().Redo(*canvas_))) {
        ++applied;
    }
    if (applied == 0) {
        return;
    }

    if (canvas_->Width() != old_w || canvas_->Height() != old_h) {
        emit canvasCropped();
    }
    RecompositeAll();
    CanvasSelectionHandler::UpdateLauncher(*this);
    emit historyChanged();
    emit strokeUpdated();
    emit strokeFinished();
}

void CanvasWidget::ZoomIn() {
    const QPoint cursor_pt = mapFromGlobal(QCursor::pos());
    if (rect().contains(cursor_pt)) {
        SetZoomAt(static_cast<float>(view_state_.zoom * 1.25), cursor_pt);
    } else {
        SetZoom(static_cast<float>(view_state_.zoom * 1.25));
    }
}

void CanvasWidget::ZoomOut() {
    const QPoint cursor_pt = mapFromGlobal(QCursor::pos());
    if (rect().contains(cursor_pt)) {
        SetZoomAt(static_cast<float>(view_state_.zoom * 0.8), cursor_pt);
    } else {
        SetZoom(static_cast<float>(view_state_.zoom * 0.8));
    }
}

void CanvasWidget::Undo() {
    CanvasStrokeHandler::SettlePendingStroke(*this);
    if (transform_tool_.IsActive()) {
        CanvasSelectionHandler::CancelTransform(*this);
        return;
    }
    // F22: com a sessão de liquify aberta, o desfazer volta um gesto dela.
    if (CanvasLiquifyHandler::UndoGesture(*this)) return;
    // Antes do coop e do histórico: os nós pendentes são só desta tela, não do documento.
    if (CanvasLineworkHandler::UndoPendingNode(*this)) return;
    if (CoopInSession()) {
        if (coop_hooks_.request_undo) {
            coop_hooks_.request_undo();
        }
        return;
    }
    ApplyHistorySteps(-1);
}

void CanvasWidget::Redo() {
    CanvasStrokeHandler::SettlePendingStroke(*this);
    if (CoopInSession()) {
        if (coop_hooks_.request_redo) {
            coop_hooks_.request_redo();
        }
        return;
    }
    ApplyHistorySteps(1);
}

void CanvasWidget::GoToHistoryStep(int done_steps, int shown_steps) {
    CanvasStrokeHandler::SettlePendingStroke(*this);
    if (!canvas_ || brush_engine_.IsInStroke()) {
        return;
    }
    if (transform_tool_.IsActive()) {
        CanvasSelectionHandler::CancelTransform(*this);
    }
    CanvasLineworkHandler::Cancel(*this);
    CanvasLiquifyHandler::Apply(*this);   // a sessão aberta vira o passo dela antes de contar
    if (!CoopInSession()) {
        ApplyHistorySteps(done_steps - static_cast<int>(History().UndoSteps()));
        return;
    }
    const std::function<void()>& request = done_steps < shown_steps ? coop_hooks_.request_undo : coop_hooks_.request_redo;
    for (int i = std::abs(done_steps - shown_steps); request && i > 0; --i) {
        request();
    }
}

void CanvasWidget::UpdateSelectionLauncher() {
    CanvasSelectionHandler::UpdateLauncher(*this);
}

void CanvasWidget::SetZoom(float zoom) {
    SetZoomAt(zoom, QPointF(width() * 0.5, height() * 0.5));
}

void CanvasWidget::SetZoomAt(float zoom, QPointF screen_anchor) {
    CanvasNavigationHandler::SetZoomAt(*this, zoom, screen_anchor);
}

void CanvasWidget::ClampPan() {
    CanvasNavigationHandler::ClampPan(*this);
}

void CanvasWidget::SetRotationDegrees(float deg) {
    const QPoint cursor_pt = mapFromGlobal(QCursor::pos());
    const bool cursor_inside = rect().contains(cursor_pt);
    const QPointF anchor = cursor_inside
        ? QPointF(cursor_pt)
        : QPointF(width() * 0.5, height() * 0.5);
    SetRotationDegreesAt(deg, anchor);
}

void CanvasWidget::SetRotationDegreesAt(float deg, QPointF screen_anchor) {
    if (!canvas_) {
        view_state_.SetRotation(DegToRad(deg));
        NotifyViewportChanged();
        update();
        return;
    }

    const Vec2 sc(width() * 0.5, height() * 0.5);
    const Vec2 anchor(screen_anchor.x(), screen_anchor.y());
    view_state_.SetRotationAt(DegToRad(deg), anchor, sc, canvas_->Width(), canvas_->Height());

    const QPoint cursor_pt = screen_anchor.toPoint();
    if (rect().contains(cursor_pt)) {
        cursor_canvas_pos_ = MapScreenToCanvas(cursor_pt);
        UpdateCursorAt(cursor_pt);
    }

    NotifyViewportChanged();
    update();
}

void CanvasWidget::ToggleFlip() {
    const QPoint cursor_pt = mapFromGlobal(QCursor::pos());
    const bool cursor_inside = rect().contains(cursor_pt);
    const QPointF anchor = cursor_inside
        ? QPointF(cursor_pt)
        : QPointF(width() * 0.5, height() * 0.5);
    ToggleFlipAt(anchor);
}

void CanvasWidget::ToggleFlipAt(QPointF screen_anchor) {
    if (!canvas_) {
        view_state_.ToggleHorizontalFlip();
        NotifyViewportChanged();
        update();
        return;
    }

    const Vec2 sc(width() * 0.5, height() * 0.5);
    const Vec2 anchor(screen_anchor.x(), screen_anchor.y());
    view_state_.ToggleHorizontalFlipAt(anchor, sc, canvas_->Width(), canvas_->Height());

    const QPoint cursor_pt = screen_anchor.toPoint();
    if (rect().contains(cursor_pt)) {
        cursor_canvas_pos_ = MapScreenToCanvas(cursor_pt);
        UpdateCursorAt(cursor_pt);
    }

    NotifyViewportChanged();
    update();
}

void CanvasWidget::RotateCCW() {
    const float cur = static_cast<float>(RadToDeg(view_state_.rotation_rad));
    SetRotationDegrees(cur - kCanvasRotateStepDegrees);
}

void CanvasWidget::RotateCW() {
    const float cur = static_cast<float>(RadToDeg(view_state_.rotation_rad));
    SetRotationDegrees(cur + kCanvasRotateStepDegrees);
}

void CanvasWidget::SetPan(float cx, float cy) {
    CanvasNavigationHandler::SetPan(*this, cx, cy);
}

void CanvasWidget::MarkTilesDirty(const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles) {
    pending_dirty_tiles_.MarkWhole(dirty_tiles);
}

void CanvasWidget::FlushPendingDirtyTiles() {
    CanvasRenderHandler::FlushPendingDirtyTiles(*this);
}

void CanvasWidget::UpdateOffscreenVisibleTiles() {
    CanvasRenderHandler::UpdateOffscreenVisibleTiles(*this);
}

void CanvasWidget::UpdateCompositeTiles(const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles) {
    CanvasRenderHandler::UpdateCompositeTiles(*this, dirty_tiles);
}

void CanvasWidget::UpdateCompositeRect(const RectI& dirty_rect) {
    CanvasRenderHandler::UpdateCompositeRect(*this, dirty_rect);
}

void CanvasWidget::RecompositeAll() {
    CanvasRenderHandler::RecompositeAll(*this);
}

void CanvasWidget::RecompositeAppearance() {
    CanvasRenderHandler::RecompositeAppearance(*this);
}

QImage CanvasWidget::GetThumbnailImage(int max_w, int max_h) const {
    if (!canvas_) {
        return QImage();
    }
    return CanvasOverlayRenderer::CreateThumbnailImage(
        tile_cache_, canvas_->Width(), canvas_->Height(), max_w, max_h);
}

void CanvasWidget::NotifyViewportChanged() {
    if (!canvas_) {
        return;
    }
    UpdateOffscreenVisibleTiles();
    const float zoom = static_cast<float>(view_state_.zoom);
    const float rot = static_cast<float>(RadToDeg(view_state_.rotation_rad));
    const Vec2 center_canvas = MapScreenToCanvas(QPointF(width() * 0.5, height() * 0.5));
    const float cx = static_cast<float>(center_canvas.x);
    const float cy = static_cast<float>(center_canvas.y);
    emit viewportChanged(zoom, rot, QPointF(cx, cy), QSizeF(width(), height()), view_state_.flip_horizontal);
    UpdateSelectionLauncher();
}

void CanvasWidget::DrawStraightLine(Vec2 p0, Vec2 p1) {
    CanvasStrokeHandler::DrawStraightLine(*this, p0, p1);
}

DocumentTransaction CanvasWidget::BeginTransaction(const std::string& desc) {
    return DocumentTransaction(*canvas_, History(), desc);
}

void CanvasWidget::BeginStrokeTransaction() {
    CanvasStrokeHandler::BeginStrokeTransaction(*this);
}

void CanvasWidget::CommitStrokeTransaction() {
    CanvasStrokeHandler::CommitStrokeTransaction(*this);
}

void CanvasWidget::CropCanvas(const RectI& target) {
    CanvasSelectionHandler::CropCanvas(*this, target);
}

QRect CanvasWidget::MapCanvasRectToScreen(const RectI& canvas_rect) const {
    return CanvasStrokeHandler::MapCanvasRectToScreen(*this, canvas_rect);
}

QRect CanvasWidget::CalculateCursorScreenRect(QPoint screen_pt) const {
    return CanvasStrokeHandler::CalculateCursorScreenRect(*this, screen_pt);
}

void CanvasWidget::UpdateCursorAt(QPoint screen_pt) {
    CanvasStrokeHandler::UpdateCursorAt(*this, screen_pt);
}

void CanvasWidget::ProcessStrokeInput(
    Vec2 screen_pos,
    double pressure,
    double tilt,
    double azimuth,
    double timestamp) {
    CanvasStrokeHandler::ProcessStrokeInput(*this, screen_pos, pressure, tilt, azimuth, timestamp);
    CanvasMemoryGuard::AfterStrokeStep(*this);
}

Vec2 CanvasWidget::MapScreenToCanvas(QPointF screen_pt) const {
    if (!canvas_) {
        return Vec2(0, 0);
    }
    const Vec2 center(width() * 0.5, height() * 0.5);
    return view_state_.ScreenToCanvas(
        Vec2(screen_pt.x(), screen_pt.y()), center, canvas_->Width(), canvas_->Height());
}

Vec2 CanvasWidget::CanvasToScreen(Vec2 canvas_pos, Vec2 screen_center) const noexcept {
    if (!canvas_) {
        return canvas_pos;
    }
    return view_state_.CanvasToScreen(
        canvas_pos, screen_center, canvas_->Width(), canvas_->Height());
}

} // namespace Draw
