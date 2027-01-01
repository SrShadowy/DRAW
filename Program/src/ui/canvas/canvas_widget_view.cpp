// CanvasWidget: a vista (zoom, giro, espelho, tons de cinza) e a conta entre a tela e a folha.
#include "canvas_widget.hpp"
#include "canvas_navigation_handler.hpp"
#include "../../core/base/types.hpp"

#include <QCursor>

namespace Draw {

namespace {

constexpr float kCanvasRotateStepDegrees = 15.0f;

} // namespace

void CanvasWidget::SetGrayscaleView(bool on) {
    if (view_state_.IsGrayscaleView() == on) {
        return;
    }
    view_state_.SetGrayscaleView(on);
    NotifyViewportChanged();
    update();
}

void CanvasWidget::SetTonesView(bool on) {
    if (view_state_.tones_view == on) {
        return;
    }
    view_state_.tones_view = on;
    NotifyViewportChanged();
    update();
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

void CanvasWidget::SetZoom(float zoom) {
    SetZoomAt(zoom, QPointF(width() * 0.5, height() * 0.5));
}

void CanvasWidget::SetZoomAt(float zoom, QPointF screen_anchor) {
    CanvasNavigationHandler::SetZoomAt(*this, zoom, screen_anchor);
}

void CanvasWidget::ClampPan() {
    CanvasNavigationHandler::ClampPan(*this);
}

// O cursor, ou o centro com ele fora do canvas.
QPointF CanvasWidget::ViewAnchor() const {
    const QPoint cursor_pt = mapFromGlobal(QCursor::pos());
    return rect().contains(cursor_pt) ? QPointF(cursor_pt) : QPointF(width() * 0.5, height() * 0.5);
}

void CanvasWidget::SetRotationDegrees(float deg) {
    SetRotationDegreesAt(deg, ViewAnchor());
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
    ReorientView(CanvasOrientation::FlipHorizontal, ViewAnchor());   // o mesmo espelho do menu do clique direito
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

void CanvasWidget::ZoomReset() {
    view_state_.SetPan(Vec2(0.0, 0.0));
    SetZoom(1.0f);
}

void CanvasWidget::RotateReset() {
    SetRotation(0.0f);
}

void CanvasWidget::ApplyViewState(const ViewState& view) {
    view_state_ = view;
    NotifyViewportChanged();
    update();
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
