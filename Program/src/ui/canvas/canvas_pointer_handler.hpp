#pragma once

#include <QMouseEvent>
#include <QTabletEvent>
#include <QPoint>
#include "../../core/base/types.hpp"

namespace Draw {

class CanvasWidget;

struct CanvasPointerEvent {
    enum class Action {
        Press,
        Move,
        Release
    };

    Action action = Action::Press;
    QPoint screen_pt;
    Vec2 screen_pos;
    Vec2 canvas_pos;
    double pressure = 1.0;
    double tilt = 0.0;
    double azimuth = 0.0;
    double timestamp = 0.0;
    bool is_tablet = false;
    Qt::MouseButton button = Qt::NoButton;
    Qt::MouseButtons buttons = Qt::NoButton;
    Qt::KeyboardModifiers modifiers = Qt::NoModifier;
};

// Despachante unificado de eventos de caneta/tablet e mouse do Canvas
class CanvasPointerHandler {
public:
    static void HandleTabletEvent(CanvasWidget& w, QTabletEvent* event);
    static void HandleMousePress(CanvasWidget& w, QMouseEvent* event);
    static void HandleMouseMove(CanvasWidget& w, QMouseEvent* event);
    static void HandleMouseRelease(CanvasWidget& w, QMouseEvent* event);
    // Encerra agora o traço em andamento, pelo mesmo caminho de soltar a caneta (nada, se não há
    // traço). Para quando o documento vai ser trocado por baixo (Draw Coop, F35).
    static void EndStrokeNow(CanvasWidget& w);

    // Fecha o traço cujo último carimbo já foi dado: motor, sala, histórico, forma automática e avisos.
    static void CompleteStroke(CanvasWidget& w, Vec2 c_pos, double release_ms);

private:
    static void UpdatePointerCursorAndEmit(
        CanvasWidget& w,
        const CanvasPointerEvent& ev,
        bool update_cursor_preview);
    static void ProcessPointer(CanvasWidget& w, const CanvasPointerEvent& ev);
    // F48: botão lateral da caneta. true = o evento já foi tratado (não segue para o traço).
    static bool HandlePenButton(CanvasWidget& w, const CanvasPointerEvent& ev, Qt::MouseButtons buttons);
    static void ProcessPointerPress(CanvasWidget& w, const CanvasPointerEvent& ev);
    static void ProcessPointerMove(CanvasWidget& w, const CanvasPointerEvent& ev);
    static void ProcessPointerRelease(CanvasWidget& w, const CanvasPointerEvent& ev);
    // `release_ms`: timestamp do evento que terminou o traço (forma automática, F26).
    static void DispatchStrokeEnd(CanvasWidget& w, Vec2 c_pos, double release_ms);
};

} // namespace Draw
