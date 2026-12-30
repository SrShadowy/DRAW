// Botões laterais da caneta (F48): o que cada um faz, do aperto ao soltar.
#include "canvas_eyedropper_handler.hpp"
#include "canvas_navigation_handler.hpp"
#include "canvas_pointer_handler.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_widget.hpp"

namespace Draw {

bool CanvasPointerHandler::HandlePenButton(CanvasWidget& w, const CanvasPointerEvent& ev,
                                           Qt::MouseButtons buttons) {
    using Gesture = PenButtonGesture;
    if (ev.action == CanvasPointerEvent::Action::Move) {
        return w.pen_button_gesture_ == Gesture::Swallow || w.pen_button_gesture_ == Gesture::Menu;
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
        if (gesture == Gesture::Menu) {
            emit w.canvasContextMenuRequested(w.mapToGlobal(ev.screen_pt));
            return true;
        }
        return gesture == Gesture::Swallow;   // navegação solta pelo caminho normal
    }
    // Aperto: o botão lateral sozinho ou segurado enquanto a ponta toca a mesa.
    const bool side_button = buttons & (Qt::RightButton | Qt::MiddleButton);
    if (!side_button && (w.pen_button_gesture_ == Gesture::Swallow || w.pen_button_gesture_ == Gesture::Menu)) {
        w.pen_button_gesture_ = Gesture::None;   // a caneta saiu da mesa antes do soltar: ele não veio
    }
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
        case PenButtonAction::ContextMenu:   // com um traço aberto, só não faz nada
            w.pen_button_gesture_ = CanvasStrokeHandler::StrokeOpen(w) ? Gesture::Swallow : Gesture::Menu;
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
            CanvasEyedropperHandler::Begin(w, ev.canvas_pos);
            return true;
        case PenButtonAction::EraserHold:
            w.pen_button_gesture_ = Gesture::Eraser;
            emit w.penEraserHoldChanged(true);
            return false;   // a ponta segue pintando, agora com a borracha
    }
    return false;
}

} // namespace Draw
