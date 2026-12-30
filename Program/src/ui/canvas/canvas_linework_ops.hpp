#pragma once

#include "canvas_pointer_handler.hpp"
#include "canvas_widget.hpp"
#include <vector>

namespace Draw {

// O que as ferramentas Linework fazem no documento; quem recebe os eventos é o CanvasLineworkHandler.
// Acesso aos privados do CanvasWidget fica concentrado nesta classe-amiga.
class LineworkOps {
public:
    static Layer* EditableLayer(CanvasWidget& w);

    static void Finish(CanvasWidget& w, DocumentTransaction& tx);

    static void CommitNewStroke(CanvasWidget& w, std::vector<ControlNode> nodes,
                                LineworkInterpolation interpolation, const char* description);

    static ControlNode NewNode(CanvasWidget& w, Vec2 pos, float pressure);

    // ---- Pen ----
    static void FinishPen(CanvasWidget& w);

    // ---- Curve / Line ----
    static void AddPendingNode(CanvasWidget& w, Vec2 pos);

    static bool FinishPending(CanvasWidget& w);

    // ---- Edit / Pressure ----
    // Edit: no nó, arrasta ou apaga (Ctrl); na linha, puxa por um nó novo ou corta (Ctrl); com Shift, em
    // qualquer lugar do traço, move ele inteiro.
    static void BeginNodeDrag(CanvasWidget& w, Layer& layer, const CanvasPointerEvent& ev);

    static void OpenDrag(CanvasWidget& w);

    static void StartNodeDrag(CanvasWidget& w, Layer& layer, const NodeHit& hit, const CanvasPointerEvent& ev);

    static void BeginStrokeMove(CanvasWidget& w, const LineworkStroke& stroke, Vec2 from);

    static void CutStroke(CanvasWidget& w, Layer& layer, const CurveHit& point);

    static void DeleteNode(CanvasWidget& w, Layer& layer, const NodeHit& hit);

    static void UpdateNodeDrag(CanvasWidget& w, Layer& layer, Vec2 canvas_pos, double screen_x);

    // ---- Weight / Color / Eraser (varrem traços sob o cursor) ----
    static void ApplyStrokeBrush(CanvasWidget& w, Layer& layer, Vec2 pos);

    static void EraseSegmentAt(CanvasWidget& w, Layer& layer, Vec2 pos);

    static const char* StrokeBrushDescription(ToolId tool);

    static void EndDrag(CanvasWidget& w);

    static bool IsNodeTool(ToolId t);
    static bool IsStrokeBrushTool(ToolId t);
    static bool IsPendingTool(ToolId t);
};

} // namespace Draw
