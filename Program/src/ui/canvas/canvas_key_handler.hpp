#pragma once

#include <QKeyEvent>

namespace Draw {

class CanvasWidget;

// Despachante modular de eventos de teclado do Canvas
class CanvasKeyHandler {
public:
    static bool HandleKeyPress(CanvasWidget& w, QKeyEvent* event);
    static bool HandleKeyRelease(CanvasWidget& w, QKeyEvent* event);

private:
    static bool HandleCtrlKeyShortcut(CanvasWidget& w, Qt::KeyboardModifiers mods, int key);
    static bool HandleBrushSizeShortcut(CanvasWidget& w, int key);
    static bool HandleConfirmOrCancelKey(CanvasWidget& w, int key);
};

} // namespace Draw
