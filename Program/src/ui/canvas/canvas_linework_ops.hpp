#pragma once

#include "canvas_pointer_handler.hpp"
#include "canvas_widget.hpp"
#include <vector>

namespace Draw {

// O que as ferramentas Linework fazem no documento; quem recebe os eventos é o CanvasLineworkHandler.
// Acesso aos privados do CanvasWidget fica concentrado nesta classe-amiga.
class LineworkOps {
public:
    static constexpr double kHitTolerancePx = 6;   // alcance do clique, em pixels de tela

    static double ScreenToCanvasDistance(const CanvasWidget& w, double screen_px);

    static Layer* EditableLayer(CanvasWidget& w);

    static void Finish(CanvasWidget& w, DocumentTransaction& tx);

    static void CommitNewStroke(CanvasWidget& w, LineworkStroke stroke, const char* description);

    static ControlNode NewNode(CanvasWidget& w, Vec2 pos, float pressure);

    // ---- Pen ----
    static void FinishPen(CanvasWidget& w);

    // ---- Curve / Line (canvas_linework_curve.cpp) ----
    // Guarda o toque da caneta e diz se é o segundo de dois seguidos no mesmo lugar.
    static bool TakePenDoubleTap(CanvasWidget& w, const CanvasPointerEvent& ev);

    // Põe um nó; no primeiro nó, fecha a forma; no segundo de dois toques da caneta, termina.
    static void PressPending(CanvasWidget& w, const CanvasPointerEvent& ev);

    // Curve: arrastar antes de soltar curva a linha no nó recém-posto.
    static void PullPending(CanvasWidget& w, const CanvasPointerEvent& ev);

    static bool ClosesPending(const CanvasWidget& w, Vec2 pos);

    static void AddPendingNode(CanvasWidget& w, Vec2 pos);

    static bool FinishPending(CanvasWidget& w, bool closed = false);

    // ---- Alças do nó escolhido no Edit (canvas_linework_curve.cpp) ----
    static const LineworkStroke* SelectedStroke(const LineworkToolState& st, const Layer& layer);

    static std::optional<LineworkSide> HandleAt(const CanvasWidget& w, const Layer& layer, Vec2 pos);

    static void BeginHandleDrag(CanvasWidget& w, Layer& layer, LineworkSide side, const CanvasPointerEvent& ev);

    // Quina vira curva e curva vira quina, no nó escolhido. false = não há nó escolhido em `pos`.
    static bool ToggleCorner(CanvasWidget& w, Layer& layer, Vec2 pos);

    // ---- Edit / Pressure ----
    // Edit: no nó, arrasta ou apaga (Ctrl); na linha, puxa por um nó novo ou corta (Ctrl); com Shift, em
    // qualquer lugar do traço, move ele inteiro.
    static void BeginNodeDrag(CanvasWidget& w, Layer& layer, const CanvasPointerEvent& ev);

    static void OpenDrag(CanvasWidget& w);

    static void StartNodeDrag(CanvasWidget& w, Layer& layer, const NodeHit& hit, const CanvasPointerEvent& ev);

    static void BeginStrokeMove(CanvasWidget& w, const LineworkStroke& stroke, Vec2 from);

    static void CutStroke(CanvasWidget& w, Layer& layer, const CurveHit& point);

    static void DeleteNode(CanvasWidget& w, Layer& layer, const NodeHit& hit);

    static void UpdateNodeDrag(CanvasWidget& w, Layer& layer, Vec2 canvas_pos, Vec2 screen_pos);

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
