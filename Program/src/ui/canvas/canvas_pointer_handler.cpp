#include "canvas_pointer_handler.hpp"
#include "canvas_auto_shape_handler.hpp"
#include "canvas_tool_dispatcher.hpp"
#include "canvas_widget.hpp"
#include "canvas_navigation_handler.hpp"
#include "canvas_linework_handler.hpp"
#include "../../core/logger.hpp"
#include "../../core/types.hpp"
#include <cmath>

namespace Draw {

namespace {

constexpr int kCatchUpIntervalMs = 16;

CanvasPointerEvent BuildMousePointerEvent(
    CanvasWidget& w,
    QMouseEvent* event,
    CanvasPointerEvent::Action action,
    double pressure) {
    CanvasPointerEvent ev;
    ev.action = action;
    ev.screen_pt = event->pos();
    ev.screen_pos = Vec2(event->position().x(), event->position().y());
    ev.canvas_pos = w.MapScreenToCanvas(event->position());
    ev.pressure = pressure;
    ev.timestamp = static_cast<double>(event->timestamp());
    ev.button = event->button();
    ev.buttons = event->buttons();
    ev.modifiers = event->modifiers();
    return ev;
}

} // namespace

void CanvasPointerHandler::UpdatePointerCursorAndEmit(
    CanvasWidget& w,
    const CanvasPointerEvent& ev,
    bool update_cursor_preview) {
    w.cursor_canvas_pos_ = ev.canvas_pos;
    if (update_cursor_preview && !w.brush_engine_.IsInStroke()) {
        w.UpdateCursorAt(ev.screen_pt);
    }
    emit w.cursorMoved(
        static_cast<int>(ev.canvas_pos.x),
        static_cast<int>(ev.canvas_pos.y),
        static_cast<float>(ev.pressure));
}

void CanvasPointerHandler::EndStrokeNow(CanvasWidget& w) {
    if (w.canvas_ && w.brush_engine_.IsInStroke()) {
        // O tempo do último ponto: sem espera no fim do traço, a forma automática não entra.
        DispatchStrokeEnd(w, w.cursor_canvas_pos_, w.last_stroke_input_.timestamp);
        return;
    }
    // Sem traço no motor, mas o estado do mouse ainda pode ter ficado preso (ex.: traço
    // recusado pelo Coop, que sai antes de BeginStroke): solta para a próxima entrada valer.
    w.is_mouse_drawing_ = false;
    w.catch_up_timer_.stop();
}

void CanvasPointerHandler::DispatchStrokeEnd(CanvasWidget& w, Vec2 c_pos, double release_ms) {
    if (!w.brush_engine_.IsInStroke()) {
        return;
    }

    w.is_mouse_drawing_ = false;
    w.catch_up_timer_.stop();
    w.brush_engine_.EndStroke(*w.canvas_);
    if (w.coop_stroke_layer_id_ >= 0 && w.coop_hooks_.stroke_end) {
        w.coop_hooks_.stroke_end(w.coop_stroke_layer_id_, w.brush_engine_.StrokeOldTiles());
    }
    w.coop_stroke_layer_id_ = -1;

    if (!w.record_file_path_.empty()) {
        w.recorded_session_.canvas_width = w.canvas_->Width();
        w.recorded_session_.canvas_height = w.canvas_->Height();
        w.recorded_session_.paper_color = w.canvas_->PaperColor();
        SaveStrokeSession(w.record_file_path_, w.recorded_session_);
    }

    w.pending_dirty_tiles_.MarkRects(w.brush_engine_.LastDirtyTiles(), w.brush_engine_.LastDirtyTileRects());
    const CanvasAutoShapeHandler::OldTiles freehand_old = CanvasAutoShapeHandler::CaptureFreehandOldTiles(w);
    w.CommitStrokeTransaction();
    CanvasAutoShapeHandler::TryApply(w, release_ms, freehand_old);   // F26
    w.has_last_stroke_point_ = true;
    w.last_stroke_point_ = c_pos;
    w.update();
    emit w.strokeUpdated();
    emit w.strokeFinished();
}

void CanvasPointerHandler::ProcessPointerPress(CanvasWidget& w, const CanvasPointerEvent& ev) {
    if (w.selection_launcher_ && w.selection_launcher_->isVisible()) {
        if (w.selection_launcher_->geometry().contains(ev.screen_pt)) {
            return;
        }
    }

    const bool ctrl_mod = (ev.modifiers & Qt::ControlModifier) || w.is_ctrl_held_;
    const bool shift_mod = (ev.modifiers & Qt::ShiftModifier) || w.is_shift_held_;
    const bool space_mod = w.is_space_held_ || w.active_tool_id_ == ToolId::Hand ||
                           (ev.buttons & Qt::MiddleButton) || (ev.button == Qt::MiddleButton);
    const bool alt_mod = (ev.modifiers & Qt::AltModifier);

    if (CanvasNavigationHandler::HandlePress(w, ev.screen_pt, ctrl_mod, shift_mod, space_mod)) {
        return;
    }

    if (alt_mod && w.active_tool_id_ != ToolId::Eyedropper) {
        w.active_nav_mode_ = CanvasWidget::NavMode::Eyedropper;
        if (w.canvas_) {
            w.nav_picked_color_ = w.canvas_->SampleCompositedPixel(
                static_cast<int32_t>(ev.canvas_pos.x),
                static_cast<int32_t>(ev.canvas_pos.y));
            emit w.colorPreviewed(w.nav_picked_color_);
        }
        w.setCursor(Qt::CrossCursor);
        return;
    }

    if (!ev.is_tablet && ev.button != Qt::LeftButton) {
        return;
    }

    if (CanvasToolDispatcher::DispatchTransformPress(w, ev.canvas_pos)) {
        return;
    }

    if (CanvasLineworkHandler::HandlePress(w, ev)) {
        return;
    }
    if (CanvasToolDispatcher::DispatchToolPress(w, ev.canvas_pos, ev.screen_pt, ev.modifiers)) {
        return;
    }

    if (!ev.is_tablet) {
        w.is_mouse_drawing_ = true;
    }
    w.catch_up_timer_.start(kCatchUpIntervalMs);
    w.ProcessStrokeInput(ev.screen_pos, ev.pressure, ev.tilt, ev.azimuth, ev.timestamp);
}

void CanvasPointerHandler::ProcessPointerMove(CanvasWidget& w, const CanvasPointerEvent& ev) {
    const bool ctrl_mod = (ev.modifiers & Qt::ControlModifier) || w.is_ctrl_held_;
    const bool shift_mod = (ev.modifiers & Qt::ShiftModifier) || w.is_shift_held_;

    if (CanvasNavigationHandler::HandleMove(w, ev.screen_pt, ev.canvas_pos)) {
        return;
    }
    if (CanvasToolDispatcher::DispatchTransformMove(w, ev.canvas_pos, shift_mod, ctrl_mod)) {
        return;
    }

    if (CanvasLineworkHandler::HandleMove(w, ev)) {
        return;
    }
    const bool is_active_drag = ev.is_tablet ? (ev.pressure > 0.0) : w.is_mouse_drawing_;
    if (CanvasToolDispatcher::DispatchToolMove(w, ev.canvas_pos, is_active_drag)) {
        return;
    }

    if (w.brush_engine_.IsInStroke()) {
        if (is_active_drag) {
            if (!w.catch_up_timer_.isActive()) {
                w.catch_up_timer_.start(kCatchUpIntervalMs);
            }
            w.ProcessStrokeInput(ev.screen_pos, ev.pressure, ev.tilt, ev.azimuth, ev.timestamp);
            return;
        }
        if (ev.is_tablet) {
            // Ponta da caneta descolou da mesa (pressão caiu a zero): finaliza o traço imediatamente
            DispatchStrokeEnd(w, ev.canvas_pos, ev.timestamp);
            return;
        }
    }

    if (!w.transform_tool_.IsActive()) {
        w.UpdateCursorShape();
    }
}

void CanvasPointerHandler::ProcessPointerRelease(CanvasWidget& w, const CanvasPointerEvent& ev) {
    if (CanvasNavigationHandler::HandleRelease(w)) {
        return;
    }
    if (CanvasToolDispatcher::DispatchTransformRelease(w)) {
        return;
    }
    if (CanvasLineworkHandler::HandleRelease(w, ev)) {
        return;
    }
    if (CanvasToolDispatcher::DispatchToolRelease(w, ev.canvas_pos)) {
        return;
    }
    DispatchStrokeEnd(w, ev.canvas_pos, ev.timestamp);
}

void CanvasPointerHandler::ProcessPointer(CanvasWidget& w, const CanvasPointerEvent& ev) {
    switch (ev.action) {
        case CanvasPointerEvent::Action::Press:
            ProcessPointerPress(w, ev);
            break;
        case CanvasPointerEvent::Action::Move:
            ProcessPointerMove(w, ev);
            break;
        case CanvasPointerEvent::Action::Release:
            ProcessPointerRelease(w, ev);
            break;
    }
}

void CanvasPointerHandler::HandleTabletEvent(CanvasWidget& w, QTabletEvent* event) {
    if (!w.hasFocus()) {
        w.setFocus(Qt::OtherFocusReason);
    }

    CanvasPointerEvent ev;
    ev.is_tablet = true;
    if (event->type() == QEvent::TabletPress) {
        ev.action = CanvasPointerEvent::Action::Press;
    } else if (event->type() == QEvent::TabletMove) {
        ev.action = CanvasPointerEvent::Action::Move;
    } else {
        ev.action = CanvasPointerEvent::Action::Release;
    }

    ev.screen_pt = event->position().toPoint();
    ev.screen_pos = Vec2(event->position().x(), event->position().y());
    ev.canvas_pos = w.MapScreenToCanvas(event->position());
    ev.pressure = event->pressure();
    ev.tilt = DegToRad(std::sqrt(
        event->xTilt() * event->xTilt() + event->yTilt() * event->yTilt()));
    ev.azimuth = std::atan2(static_cast<double>(event->yTilt()), static_cast<double>(event->xTilt()));
    ev.timestamp = static_cast<double>(event->timestamp());
    ev.buttons = event->buttons();
    ev.modifiers = event->modifiers();

    UpdatePointerCursorAndEmit(w, ev, true);
    ProcessPointer(w, ev);
    event->accept();
}

void CanvasPointerHandler::HandleMousePress(CanvasWidget& w, QMouseEvent* event) {
    if (!w.hasFocus()) {
        w.setFocus(Qt::MouseFocusReason);
    }

    // Duas pressões do botão esquerdo sem um soltar no meio: o soltar anterior se perdeu. Fecha
    // o traço órfão antes de começar outro, em vez de continuar o mesmo com o estado preso.
    if (event->button() == Qt::LeftButton && w.is_mouse_drawing_) {
        EndStrokeNow(w);
        LOG_DEBUG("Canvas", "Pressão sem soltar anterior; traço órfão encerrado.");
    }

    const CanvasPointerEvent ev = BuildMousePointerEvent(
        w, event, CanvasPointerEvent::Action::Press, 1.0);
    UpdatePointerCursorAndEmit(w, ev, true);
    ProcessPointer(w, ev);
    event->accept();
}

void CanvasPointerHandler::HandleMouseMove(CanvasWidget& w, QMouseEvent* event) {
    // Mouse sem fio dormindo/reconectando (ou foco trocado no meio do arrasto) pode engolir o
    // evento de soltar: o arrasto fica preso pintando/navegando e cliques seguintes param de
    // fazer sentido. Num arrasto real o botão sempre vem em `buttons()`; sem ele, encerra.
    if (event->buttons() == Qt::NoButton) {
        if (w.is_mouse_drawing_) {
            EndStrokeNow(w);
            LOG_DEBUG("Canvas", "Soltar do mouse perdido; estado do traço liberado.");
        }
        CanvasNavigationHandler::HandleRelease(w);
    }

    const double pressure = w.is_mouse_drawing_ ? 1.0 : 0.0;
    const CanvasPointerEvent ev = BuildMousePointerEvent(
        w, event, CanvasPointerEvent::Action::Move, pressure);
    UpdatePointerCursorAndEmit(w, ev, !w.is_mouse_drawing_);
    ProcessPointer(w, ev);
    event->accept();
}

void CanvasPointerHandler::HandleMouseRelease(CanvasWidget& w, QMouseEvent* event) {
    const CanvasPointerEvent ev = BuildMousePointerEvent(
        w, event, CanvasPointerEvent::Action::Release, 0.0);
    ProcessPointer(w, ev);
    event->accept();
}

} // namespace Draw
