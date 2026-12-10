#pragma once

#include "../../core/types.hpp"
#include <QRect>
#include <QPoint>

namespace Draw {

class CanvasWidget;

// Manipulador modular de execução e transação de traços (Clean Architecture/Gate G5)
class CanvasStrokeHandler {
public:
    static void ProcessStrokeInput(CanvasWidget& widget, Vec2 screen_pos,
                                   double pressure, double tilt, double azimuth,
                                   double timestamp = 0.0);
    static void DrawStraightLine(CanvasWidget& widget, Vec2 p0, Vec2 p1);
    static void BeginStrokeTransaction(CanvasWidget& widget);
    static void CommitStrokeTransaction(CanvasWidget& widget);

    static QRect CalculateCursorScreenRect(const CanvasWidget& widget, QPoint screen_pt);
    static QRect MapCanvasRectToScreen(const CanvasWidget& widget, const RectI& canvas_rect);
    static void UpdateCursorAt(CanvasWidget& widget, QPoint screen_pt);
};

} // namespace Draw
