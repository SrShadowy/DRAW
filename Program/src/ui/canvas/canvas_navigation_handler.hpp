#pragma once

#include <QPoint>
#include <QPointF>
#include "../../core/base/types.hpp"

namespace Draw {

class CanvasWidget;

// O arraste que move a vista (ou o conta-gotas e o ajuste do pincel, que usam o mesmo caminho).
struct CanvasNavigationState {
    enum class Mode { None, Pan, Zoom, Rotate, Eyedropper, BrushAdjust };
    Mode mode = Mode::None;
    QPoint start_pos;
    double start_value = 0.0;   // o zoom ou o ângulo de quando o arraste começou
    Vec2 start_pan{0.0, 0.0};
    bool is_panning = false;
    QPoint last_pan_pos;
};

class CanvasNavigationHandler {
public:
    static bool HandlePress(CanvasWidget& w, QPoint pos, bool drag_zoom, bool drag_rotate, bool pan);
    static bool HandleMove(CanvasWidget& w, QPoint pos, Vec2 c_pos);
    static bool HandleRelease(CanvasWidget& w);
    static void ClampPan(CanvasWidget& w);
    static void UpdateCursorShape(CanvasWidget& w);
    static void SetZoomAt(CanvasWidget& w, float zoom, QPointF screen_anchor);
    static void SetPan(CanvasWidget& w, float cx, float cy);
};

} // namespace Draw
