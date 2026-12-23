#include <chrono>
#include <cstdio>
static double TmpNow(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
#include "canvas_pointer_handler.hpp"
#include "canvas_auto_shape_handler.hpp"
#include "canvas_brush_drag_handler.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_tool_dispatcher.hpp"
#include "canvas_widget.hpp"
#include "canvas_navigation_handler.hpp"
#include "canvas_linework_handler.hpp"
#include "canvas_input_filter.hpp"
#include "../../core/base/logger.hpp"
#include "../../core/base/types.hpp"
#include <cmath>

namespace Draw {

namespace {

constexpr int kCatchUpIntervalMs = 16;

// F49: a curva da mesa ajusta a pressão que vira traço. Só a da caneta (o mouse pinta com 1) e só
// aqui: "caneta encostada" continua sendo a pressão crua acima de zero, então uma curva que leve o
// começo a zero não corta o traço.
double StrokePressure(const CanvasWidget& w, const CanvasPointerEvent& ev) noexcept {
    return ev.is_tablet ? ApplyPressureCurve(w.GetInputSettings().pressure_curve, ev.pressure)
                        : ev.pressure;
}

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
    if (w.canvas_ && CanvasStrokeHandler::StrokeOpen(w)) {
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
    if (CanvasStrokeHandler::EndWorkerStroke(w, c_pos)) return;   // pincelada em segundo plano
    if (!w.brush_engine_.IsInStroke()) return;

    w.is_mouse_drawing_ = false;
    w.catch_up_timer_.stop();
    const double c0=TmpNow();
    CanvasStrokeHandler::EndEngineStroke(w);
    const double c1=TmpNow();
    const bool mirrored = CanvasSymmetryHandler::EndStroke(w);   // F41e
    if (w.coop_stroke_layer_id_ >= 0 && w.coop_hooks_.stroke_end) {
        w.coop_hooks_.stroke_end(w.coop_stroke_layer_id_, w.LiveStrokeOldTiles());
    }
    CanvasSymmetryHandler::ReleaseRoomTiles(w);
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
    std::fprintf(stderr,"TMP motor %.1f historico %.1f\n",c1-c0,TmpNow()-c1);
    // F26. Com cópias espelhadas não há forma automática (ela refaria só o traço original), nem ao
    // pintar na máscara (F25: ela refaz o traço nos pixels): os pontos nem foram guardados, então o
    // aviso também não aparece.
    if (mirrored || w.brush_engine_.PaintsMask()) {
        w.auto_shape_points_.clear();
    } else {
        CanvasAutoShapeHandler::TryApply(w, release_ms, freehand_old);
    }
    w.has_last_stroke_point_ = true;
    w.last_stroke_point_ = CanvasGuideHandler::EndStroke(w, c_pos);   // o fim encaixado, com guia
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

    // F48: as teclas vêm da tabela de modificadoras (Preferências → Atalhos). O botão do meio do
    // mouse segue sendo mão; o da caneta passa pela tabela de botões (HandleTabletEvent).
    const bool middle_mouse = !ev.is_tablet &&
                              ((ev.buttons & Qt::MiddleButton) || ev.button == Qt::MiddleButton);
    const bool pan = w.ModifierHeld(ModifierFunction::Pan, ev.modifiers) ||
                     w.active_tool_id_ == ToolId::Hand || middle_mouse;
    const bool drag_zoom = w.ModifierHeld(ModifierFunction::DragZoom, ev.modifiers);
    const bool drag_rotate = w.ModifierHeld(ModifierFunction::DragRotate, ev.modifiers);
    const bool temp_eyedropper = w.TempEyedropperHeld(ev.modifiers);

    if (CanvasNavigationHandler::HandlePress(w, ev.screen_pt, drag_zoom, drag_rotate, pan)) {
        return;
    }

    // F36c: Ctrl+Alt + arrastar ajusta o pincel e vence o conta-gotas temporário.
    if (CanvasBrushDragHandler::HandlePress(w, ev)) {
        return;
    }

    if (temp_eyedropper && w.active_tool_id_ != ToolId::Eyedropper) {
        BeginTempEyedropper(w, ev);
        return;
    }

    if (!ev.is_tablet && ev.button != Qt::LeftButton) {
        return;
    }
    if (!CanvasStrokeHandler::ChainsWorkerStroke(w, ev.modifiers)) CanvasStrokeHandler::SettlePendingStroke(w);
    if (CanvasToolDispatcher::DispatchTransformPress(w, ev.canvas_pos)) {
        return;
    }

    if (CanvasLineworkHandler::HandlePress(w, ev)) {
        return;
    }
    if (CanvasLiquifyHandler::HandlePointer(w, ev)) return;   // F22
    if (CanvasToolDispatcher::DispatchToolPress(w, ev.canvas_pos, ev.screen_pt, ev.modifiers)) {
        return;
    }

    if (!ev.is_tablet) {
        w.is_mouse_drawing_ = true;
    }
    w.catch_up_timer_.start(kCatchUpIntervalMs);
    w.ProcessStrokeInput(ev.screen_pos, StrokePressure(w, ev), ev.tilt, ev.azimuth, ev.timestamp);
}

void CanvasPointerHandler::ProcessPointerMove(CanvasWidget& w, const CanvasPointerEvent& ev) {
    const bool keep_aspect = w.ModifierHeld(ModifierFunction::TransformKeepAspect, ev.modifiers);
    const bool distort = w.ModifierHeld(ModifierFunction::TransformDistort, ev.modifiers);

    if (CanvasNavigationHandler::HandleMove(w, ev.screen_pt, ev.canvas_pos)) {
        return;
    }
    if (CanvasToolDispatcher::DispatchTransformMove(w, ev.canvas_pos, keep_aspect, distort)) {
        return;
    }

    if (CanvasLineworkHandler::HandleMove(w, ev)) {
        return;
    }
    if (CanvasLiquifyHandler::HandlePointer(w, ev)) return;
    const bool is_active_drag = ev.is_tablet ? (ev.pressure > 0.0) : w.is_mouse_drawing_;
    if (CanvasToolDispatcher::DispatchToolMove(w, ev.canvas_pos, is_active_drag)) {
        return;
    }

    if (CanvasStrokeHandler::StrokeOpen(w)) {
        if (is_active_drag) {
            if (!w.catch_up_timer_.isActive()) {
                w.catch_up_timer_.start(kCatchUpIntervalMs);
            }
            w.ProcessStrokeInput(ev.screen_pos, StrokePressure(w, ev), ev.tilt, ev.azimuth, ev.timestamp);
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
    if (CanvasLiquifyHandler::HandlePointer(w, ev)) return;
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

void CanvasPointerHandler::BeginTempEyedropper(CanvasWidget& w, const CanvasPointerEvent& ev) {
    w.active_nav_mode_ = CanvasWidget::NavMode::Eyedropper;
    if (w.canvas_) {
        w.nav_picked_color_ = w.canvas_->SampleCompositedPixel(static_cast<int32_t>(ev.canvas_pos.x),
                                                               static_cast<int32_t>(ev.canvas_pos.y));
        emit w.colorPreviewed(w.nav_picked_color_);
    }
    w.setCursor(Qt::CrossCursor);
}

bool CanvasPointerHandler::HandlePenButton(CanvasWidget& w, const CanvasPointerEvent& ev,
                                           Qt::MouseButtons buttons) {
    using Gesture = CanvasWidget::PenButtonGesture;
    if (ev.action == CanvasPointerEvent::Action::Move) {
        return w.pen_button_gesture_ == Gesture::Swallow;
    }
    if (ev.action == CanvasPointerEvent::Action::Release) {
        const Gesture gesture = w.pen_button_gesture_;
        if (gesture == Gesture::None || buttons & (Qt::RightButton | Qt::MiddleButton)) {
            return false;
        }
        w.pen_button_gesture_ = Gesture::None;
        if (gesture == Gesture::Eraser) {
            ProcessPointer(w, ev);   // fecha o traço com a borracha ainda ligada
            emit w.penEraserHoldChanged(false);
            return true;
        }
        return gesture == Gesture::Swallow;   // navegação solta pelo caminho normal
    }
    // Aperto: o botão lateral sozinho ou segurado enquanto a ponta toca a mesa.
    if (w.pen_button_gesture_ != Gesture::None) {
        return w.pen_button_gesture_ != Gesture::Eraser;
    }
    PenButton button;
    if (buttons & Qt::RightButton) {
        button = PenButton::Lower;
    } else if (buttons & Qt::MiddleButton) {
        button = PenButton::Upper;
    } else {
        return false;
    }
    const PenButtonBinding& binding = w.GetInputSettings().Binding(button);
    switch (binding.action) {
        case PenButtonAction::None:
            w.pen_button_gesture_ = Gesture::Swallow;
            return true;
        case PenButtonAction::Shortcut:
            w.pen_button_gesture_ = Gesture::Swallow;
            emit w.penShortcutRequested(QString::fromStdString(binding.shortcut_key));
            return true;
        case PenButtonAction::Pan:
        case PenButtonAction::DragZoom:
        case PenButtonAction::DragRotate:
            w.pen_button_gesture_ = Gesture::Navigation;
            CanvasNavigationHandler::HandlePress(w, ev.screen_pt,
                                                 binding.action == PenButtonAction::DragZoom,
                                                 binding.action == PenButtonAction::DragRotate, true);
            return true;
        case PenButtonAction::Eyedropper:
            w.pen_button_gesture_ = Gesture::Navigation;
            BeginTempEyedropper(w, ev);
            return true;
        case PenButtonAction::EraserHold:
            w.pen_button_gesture_ = Gesture::Eraser;
            emit w.penEraserHoldChanged(true);
            return false;   // a ponta segue pintando, agora com a borracha
    }
    return false;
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
    if (!HandlePenButton(w, ev, event->buttons())) {
        ProcessPointer(w, ev);
    }
    event->accept();
}

void CanvasPointerHandler::HandleMousePress(CanvasWidget& w, QMouseEvent* event) {
    if (ShouldIgnoreMouse(*event, w.tablet_seen_)) {   // F45: toque ou cópia da caneta
        event->accept();
        return;
    }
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
    if (ShouldIgnoreMouse(*event, w.tablet_seen_)) {
        event->accept();
        return;
    }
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
    if (ShouldIgnoreMouse(*event, w.tablet_seen_)) {
        event->accept();
        return;
    }
    const CanvasPointerEvent ev = BuildMousePointerEvent(
        w, event, CanvasPointerEvent::Action::Release, 0.0);
    ProcessPointer(w, ev);
    event->accept();
}

} // namespace Draw
