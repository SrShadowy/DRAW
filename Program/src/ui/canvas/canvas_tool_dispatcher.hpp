#pragma once

#include <QPoint>
#include <Qt>
#include "../../core/base/types.hpp"

namespace Draw {

class CanvasWidget;

/**
 * Despacha press, move e release para TransformTool e ferramentas interativas
 * do canvas (conta-gotas, balde, gradiente, recorte, mover, seleção e zoom/rotação).
 */
class CanvasToolDispatcher {
public:
    static bool DispatchTransformPress(CanvasWidget& w, Vec2 c_pos);
    static bool DispatchTransformMove(CanvasWidget& w, Vec2 c_pos, bool keep_aspect, bool ctrl_held);
    static bool DispatchTransformRelease(CanvasWidget& w);

    static bool DispatchToolPress(CanvasWidget& w, Vec2 c_pos, QPoint screen_pt, Qt::KeyboardModifiers mods);
    static bool DispatchToolMove(CanvasWidget& w, Vec2 c_pos, bool is_dragging);
    static bool DispatchToolRelease(CanvasWidget& w, Vec2 c_pos);
    // Arraste do Mover: desloca as camadas até a última posição do ponteiro. Chamado uma vez por
    // repintura, para vários movimentos entre dois quadros custarem um deslocamento só.
    static void ApplyPendingMove(CanvasWidget& w);

private:
    static bool ApplyBucketToolFill(CanvasWidget& w, Vec2 c_pos);
    static bool ApplyGradientToolFill(CanvasWidget& w);
    static bool DispatchMoveAndSelectionPress(CanvasWidget& w, Vec2 c_pos, Qt::KeyboardModifiers mods);
};

} // namespace Draw
