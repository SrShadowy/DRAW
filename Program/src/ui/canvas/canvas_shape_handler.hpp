#pragma once

#include "../../core/base/types.hpp"
#include "../../tools/shape_tool.hpp"

class QPainter;

namespace Draw {

class CanvasWidget;
struct CanvasPointerEvent;

// F54 — a forma sendo arrastada e as opções do painel.
struct CanvasShapeState {
    ShapeSettings settings;
    bool dragging = false;
    bool keep_proportion = false;
    Vec2 start;
    Vec2 cursor;
};

// F54 — ferramenta Formas: arrastar mostra a prévia e soltar desenha com o pincel ativo, pelo caminho
// da reta com Shift (CanvasStrokeHandler::DrawPath): motor, simetria, sala e um passo de desfazer.
// O preenchimento é o da forma à mão do balde (F63).
class CanvasShapeHandler {
public:
    // Aperto, movimento e soltar. true = o evento era da ferramenta.
    static bool HandlePointer(CanvasWidget& w, const CanvasPointerEvent& ev);
    // Larga o arraste sem desenhar. false = não havia nenhum.
    static bool Cancel(CanvasWidget& w);
    static void SetSettings(CanvasWidget& w, const ShapeSettings& settings);
    // Prévia, com o pintor já em coordenadas de canvas.
    static void DrawOverlay(QPainter& painter, const CanvasWidget& w);

private:
    static void Finish(CanvasWidget& w);
};

} // namespace Draw
