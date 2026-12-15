#pragma once

#include <QPoint>
#include <QPointF>
#include "../../core/base/types.hpp"

namespace Draw {

class CanvasWidget;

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
