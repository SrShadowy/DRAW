#pragma once

#include "canvas_pointer_handler.hpp"
#include <QPainter>

namespace Draw {

class CanvasWidget;

// Ferramentas da camada Linework (Pen, Curve, Line, Edit, Pressure, Weight, Color, Eraser).
// Toda mutação passa por DocumentTransaction (undo/redo de traços, F8b).
// Os Handle* devolvem true quando consumiram o evento: com ferramenta Linework ativa o evento
// nunca segue para o caminho do pincel raster.
class CanvasLineworkHandler {
public:
    static bool HandlePress(CanvasWidget& w, const CanvasPointerEvent& ev);
    static bool HandleMove(CanvasWidget& w, const CanvasPointerEvent& ev);
    static bool HandleRelease(CanvasWidget& w, const CanvasPointerEvent& ev);
    // Do mouse; o da caneta é reconhecido em HandlePress, porque o Qt não o gera.
    static bool HandleDoubleClick(CanvasWidget& w, Qt::KeyboardModifiers modifiers);
    // Enter conclui Curve/Line; Esc cancela o traço em andamento ou o arrasto.
    static bool HandleKey(CanvasWidget& w, int key);
    // Descarta traço em andamento e desfaz arrasto aberto (troca de ferramenta).
    static void Cancel(CanvasWidget& w);
    // Desfazer com Curve/Line em andamento: tira o último nó clicado. A curva ainda não está no
    // documento, então não mexe no histórico. false = não havia nó pendente (segue o desfazer comum).
    static bool UndoPendingNode(CanvasWidget& w);
    // Arraste de nó: leva o nó até a última posição do ponteiro. Chamado uma vez por repintura, para
    // vários movimentos entre dois quadros custarem uma rasterização só.
    static void ApplyPendingDrag(CanvasWidget& w);
    // Prévia e alças, em coordenadas de canvas (painter já com a transformação de visão).
    static void DrawOverlay(QPainter& painter, CanvasWidget& w);
};

} // namespace Draw
