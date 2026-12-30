#include "canvas_navigation_handler.hpp"
#include "canvas_brush_drag_handler.hpp"
#include "canvas_widget.hpp"
#include "selection_cursor.hpp"
#include "../../core/base/types.hpp"
#include <cmath>
#include <limits>

namespace Draw {

namespace {

constexpr double kDragZoomSensitivity = 1.008;
constexpr double kMinVisibleCanvasFraction = 0.10;
constexpr double kMinVisibleCanvasPixels = 20.0;
constexpr double kMinZoomChangeEpsilon = 1e-6;

} // namespace

bool CanvasNavigationHandler::HandlePress(CanvasWidget& w, QPoint pos, bool drag_zoom, bool drag_rotate, bool pan) {
    if (!pan && w.nav_.mode == CanvasNavigationState::Mode::None) {
        return false;
    }
    if (drag_zoom) {
        w.nav_.mode = CanvasNavigationState::Mode::Zoom;
        w.nav_.start_pos = pos;
        w.nav_.start_value = w.ViewportZoom();
        w.nav_.start_pan = w.ViewportPan();
        w.setCursor(Qt::SizeVerCursor);
    } else if (drag_rotate) {
        w.nav_.mode = CanvasNavigationState::Mode::Rotate;
        w.nav_.start_pos = pos;
        w.nav_.start_value = w.ViewportRotation();
        w.setCursor(Qt::PointingHandCursor);
    } else {
        w.nav_.mode = CanvasNavigationState::Mode::Pan;
        w.nav_.last_pan_pos = pos;
        w.setCursor(Qt::ClosedHandCursor);
    }
    CanvasEyedropperHandler::RefreshLoupe(w);   // some enquanto a vista anda; volta ao soltar
    return true;
}

bool CanvasNavigationHandler::HandleMove(CanvasWidget& w, QPoint pos, Vec2 c_pos) {
    if (w.nav_.mode == CanvasNavigationState::Mode::None) {
        return false;
    }
    if (w.nav_.mode == CanvasNavigationState::Mode::Pan) {
        QPoint delta = pos - w.nav_.last_pan_pos;
        w.nav_.last_pan_pos = pos;
        Vec2 pan = w.ViewportPan();
        w.SetViewportPan(Vec2(pan.x + delta.x(), pan.y + delta.y()));
        w.ClampPan();
        w.NotifyViewportChanged();
    } else if (w.nav_.mode == CanvasNavigationState::Mode::Zoom) {
        int delta = (w.nav_.start_pos.y() - pos.y()) + (pos.x() - w.nav_.start_pos.x());
        double target_zoom = std::clamp(
            static_cast<double>(w.nav_.start_value * std::pow(kDragZoomSensitivity, delta)),
            ViewState::kMinZoom,
            ViewState::kMaxZoom);

        Vec2 sc(w.width() * 0.5, w.height() * 0.5);
        Vec2 v(w.nav_.start_pos.x() - sc.x, w.nav_.start_pos.y() - sc.y);
        double ratio = target_zoom / w.nav_.start_value;
        Vec2 p = v - ratio * (v - w.nav_.start_pan);

        w.SetViewportZoom(target_zoom);
        w.SetViewportPan(p);
        w.ClampPan();
        w.NotifyViewportChanged();

    } else if (w.nav_.mode == CanvasNavigationState::Mode::Rotate) {
        QPointF ctr(w.width() * 0.5, w.height() * 0.5);
        double a0 = std::atan2(w.nav_.start_pos.y() - ctr.y(), w.nav_.start_pos.x() - ctr.x());
        double a1 = std::atan2(pos.y() - ctr.y(), pos.x() - ctr.x());
        w.SetRotationDegrees(static_cast<float>(RadToDeg(w.nav_.start_value + (a1 - a0))));
    } else if (w.nav_.mode == CanvasNavigationState::Mode::Eyedropper) {
        CanvasEyedropperHandler::Drag(w, c_pos);
    } else if (w.nav_.mode == CanvasNavigationState::Mode::BrushAdjust) {
        CanvasBrushDragHandler::Drag(w, pos);
    }
    w.update();
    return true;
}

bool CanvasNavigationHandler::HandleRelease(CanvasWidget& w) {
    if (w.nav_.mode == CanvasNavigationState::Mode::None) {
        return false;
    }
    if (w.nav_.mode == CanvasNavigationState::Mode::Eyedropper) {
        CanvasEyedropperHandler::End(w);
    }
    if (w.nav_.mode == CanvasNavigationState::Mode::BrushAdjust) {
        w.update();   // F36c: o indicador some e o anel volta para o cursor
    }
    w.nav_.mode = CanvasNavigationState::Mode::None;
    w.UpdateCursorShape();
    return true;
}

void CanvasNavigationHandler::ClampPan(CanvasWidget& w) {
    if (!w.canvas_ || w.width() <= 0 || w.height() <= 0) {
        return;
    }

    double zoom = w.ViewportZoom();
    double rot = w.ViewportRotation();
    bool flipped = w.IsHorizontalFlipped();
    double hw = w.canvas_->Width() * 0.5;
    double hh = w.canvas_->Height() * 0.5;

    Vec2 corners[4] = {
        Vec2(-hw, -hh), Vec2(hw, -hh),
        Vec2(-hw, hh), Vec2(hw, hh)
    };

    double cos_a = std::cos(rot);
    double sin_a = std::sin(rot);

    double min_x = std::numeric_limits<double>::max();
    double max_x = std::numeric_limits<double>::lowest();
    double min_y = std::numeric_limits<double>::max();
    double max_y = std::numeric_limits<double>::lowest();

    for (int i = 0; i < 4; ++i) {
        double cx = corners[i].x;
        double cy = corners[i].y;
        if (flipped) {
            cx = -cx;
        }
        cx *= zoom;
        cy *= zoom;
        double rx = cx * cos_a - cy * sin_a;
        double ry = cx * sin_a + cy * cos_a;
        min_x = std::min(min_x, rx);
        max_x = std::max(max_x, rx);
        min_y = std::min(min_y, ry);
        max_y = std::max(max_y, ry);
    }

    double box_w = max_x - min_x;
    double box_h = max_y - min_y;
    double vw = static_cast<double>(w.width());
    double vh = static_cast<double>(w.height());

    // Pelo menos 10% da folha (ou do campo de visão) deve permanecer visível
    double min_visible_x = std::min(
        box_w,
        std::max(kMinVisibleCanvasPixels, std::min(kMinVisibleCanvasFraction * box_w, vw * kMinVisibleCanvasFraction)));
    double min_visible_y = std::min(
        box_h,
        std::max(kMinVisibleCanvasPixels, std::min(kMinVisibleCanvasFraction * box_h, vh * kMinVisibleCanvasFraction)));

    double min_pan_x = min_visible_x - (vw * 0.5) - max_x;
    double max_pan_x = (vw * 0.5) - min_visible_x - min_x;

    double min_pan_y = min_visible_y - (vh * 0.5) - max_y;
    double max_pan_y = (vh * 0.5) - min_visible_y - min_y;

    if (min_pan_x > max_pan_x) {
        std::swap(min_pan_x, max_pan_x);
    }
    if (min_pan_y > max_pan_y) {
        std::swap(min_pan_y, max_pan_y);
    }

    Vec2 pan = w.ViewportPan();
    double clamped_x = std::clamp(pan.x, min_pan_x, max_pan_x);
    double clamped_y = std::clamp(pan.y, min_pan_y, max_pan_y);

    if (clamped_x != pan.x || clamped_y != pan.y) {
        w.SetViewportPan(Vec2(clamped_x, clamped_y));
    }
}


void CanvasNavigationHandler::UpdateCursorShape(CanvasWidget& w) {
    if (w.transform_tool_.IsActive()) {
        return;
    }

    if (w.nav_.mode == CanvasNavigationState::Mode::Pan || w.nav_.is_panning) {
        w.setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (w.nav_.mode == CanvasNavigationState::Mode::Zoom) {
        w.setCursor(Qt::SizeVerCursor);
        return;
    }
    if (w.nav_.mode == CanvasNavigationState::Mode::Rotate) {
        w.setCursor(Qt::PointingHandCursor);
        return;
    }

    if (w.ModifierHeld(ModifierFunction::Pan) || w.active_tool_id_ == ToolId::Hand) {
        if (w.ModifierHeld(ModifierFunction::DragZoom)) {
            w.setCursor(Qt::SizeVerCursor);
        } else if (w.ModifierHeld(ModifierFunction::DragRotate)) {
            w.setCursor(Qt::PointingHandCursor);
        } else {
            w.setCursor(Qt::OpenHandCursor);
        }
        return;
    }

    if (CanvasSheetGuideHandler::ApplyHoverCursor(w)) {
        return;
    }

    if (w.active_tool_id_ == ToolId::Pen || w.active_tool_id_ == ToolId::Brush ||
        w.active_tool_id_ == ToolId::Airbrush || w.active_tool_id_ == ToolId::Water ||
        w.active_tool_id_ == ToolId::Marker || w.active_tool_id_ == ToolId::Eraser ||
        w.active_tool_id_ == ToolId::Blur || w.active_tool_id_ == ToolId::Smudge) {
        w.setCursor(Qt::BlankCursor);
        return;
    }

    if (IsSelectionTool(w.active_tool_id_)) {
        w.setCursor(SelectionCursor(CombineModeFromKeys(w.ModifierHeld(ModifierFunction::SelectionAdd),
                                                        w.ModifierHeld(ModifierFunction::SelectionSubtract))));
        return;
    }

    if (w.active_tool_id_ == ToolId::Eyedropper || w.active_tool_id_ == ToolId::Crop ||
        w.active_tool_id_ == ToolId::Gradient || w.active_tool_id_ == ToolId::Ruler ||
        w.active_tool_id_ == ToolId::Liquify || w.active_tool_id_ == ToolId::Shape ||
        IsLineworkTool(w.active_tool_id_)) {
        w.setCursor(Qt::CrossCursor);
        return;
    }

    if (w.active_tool_id_ == ToolId::Move) {
        w.setCursor(Qt::SizeAllCursor);
        return;
    }

    w.setCursor(Qt::ArrowCursor);
}

void CanvasNavigationHandler::SetZoomAt(CanvasWidget& w, float zoom, QPointF screen_anchor) {
    if (!w.canvas_) {
        return;
    }

    double old_zoom = w.ViewportZoom();
    double target_zoom = std::clamp(static_cast<double>(zoom), ViewState::kMinZoom, ViewState::kMaxZoom);
    if (std::abs(target_zoom - old_zoom) < kMinZoomChangeEpsilon) {
        return;
    }

    Vec2 sc(w.width() * 0.5, w.height() * 0.5);
    Vec2 v(screen_anchor.x() - sc.x, screen_anchor.y() - sc.y);
    Vec2 p0 = w.ViewportPan();

    double ratio = target_zoom / old_zoom;
    Vec2 p1 = v - ratio * (v - p0);

    w.SetViewportZoom(target_zoom);
    w.SetViewportPan(p1);
    ClampPan(w);
    w.NotifyViewportChanged();
    w.update();
}

void CanvasNavigationHandler::SetPan(CanvasWidget& w, float cx, float cy) {
    if (!w.canvas_) {
        return;
    }
    double dx = cx - w.canvas_->Width() * 0.5;
    double dy = cy - w.canvas_->Height() * 0.5;
    if (w.IsHorizontalFlipped()) {
        dx = -dx;
    }
    dx *= w.ViewportZoom();
    dy *= w.ViewportZoom();
    double cos_a = std::cos(w.ViewportRotation());
    double sin_a = std::sin(w.ViewportRotation());
    double rx = dx * cos_a - dy * sin_a;
    double ry = dx * sin_a + dy * cos_a;
    w.SetViewportPan(Vec2(-rx, -ry));
    ClampPan(w);
    w.NotifyViewportChanged();
    w.update();
}

// A vista guarda "espelha e depois gira": espelhar o que está na tela inverte também o ângulo.
void CanvasWidget::ReorientView(CanvasOrientation op, QPointF screen_anchor) {
    constexpr float kQuarterTurnDeg = 90.0f;
    constexpr float kHalfTurnDeg = 180.0f;
    const float angle = static_cast<float>(RadToDeg(view_state_.rotation_rad));
    switch (op) {
    case CanvasOrientation::RotateCw:
        SetRotationDegreesAt(angle + kQuarterTurnDeg, screen_anchor);
        return;
    case CanvasOrientation::RotateCcw:
        SetRotationDegreesAt(angle - kQuarterTurnDeg, screen_anchor);
        return;
    case CanvasOrientation::Rotate180:
        SetRotationDegreesAt(angle + kHalfTurnDeg, screen_anchor);
        return;
    case CanvasOrientation::FlipHorizontal:
        ToggleFlipAt(screen_anchor);
        SetRotationDegreesAt(-angle, screen_anchor);
        return;
    case CanvasOrientation::FlipVertical:
        ToggleFlipAt(screen_anchor);
        SetRotationDegreesAt(kHalfTurnDeg - angle, screen_anchor);
        return;
    }
}

void CanvasWidget::ResetViewOrientation(QPointF screen_anchor) {
    if (view_state_.flip_horizontal) {
        ToggleFlipAt(screen_anchor);
    }
    SetRotationDegreesAt(0.0f, screen_anchor);
}

} // namespace Draw
