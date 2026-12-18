#pragma once

#include "../../core/base/types.hpp"
#include <QRect>
#include <QPoint>

namespace Draw {

class BrushEngine;
class CanvasWidget;
class DocumentTransaction;

// Manipulador modular de execução e transação de traços (Clean Architecture/Gate G5)
class CanvasStrokeHandler {
public:
    static void ProcessStrokeInput(CanvasWidget& widget, Vec2 screen_pos,
                                   double pressure, double tilt, double azimuth,
                                   double timestamp = 0.0);
    static void DrawStraightLine(CanvasWidget& widget, Vec2 p0, Vec2 p1);
    // Shift-Linha (reta do último ponto até o clique) só vale para ferramenta de pincel, sem
    // transformação, mover ou pan em curso. Decide a guia desenhada e o clique.
    [[nodiscard]] static bool StraightLineShiftAvailable(const CanvasWidget& widget);
    // Retângulo de tela da linha-guia da reta (vazio quando ela não aparece).
    [[nodiscard]] static QRect StraightGuideScreenRect(const CanvasWidget& w);
    static void BeginStrokeTransaction(CanvasWidget& widget);
    static void CommitStrokeTransaction(CanvasWidget& widget);
    // Entrega a `tx` os retratos dos ladrilhos que `engine` tocou: os da máscara quando o traço
    // pinta nela (F25), senão os de cor e de umidade.
    static void AdoptStrokeOldTiles(DocumentTransaction& tx, const BrushEngine& engine, int layer_id);
    // O traço que vai começar pinta na máscara da camada ativa? Ajusta o motor. false = a sala do
    // Draw Coop não deixa (a máscara não trafega) e o traço não deve começar.
    static bool PrepareStrokeTarget(CanvasWidget& widget);

    static QRect CalculateCursorScreenRect(const CanvasWidget& widget, QPoint screen_pt);
    static QRect MapCanvasRectToScreen(const CanvasWidget& widget, const RectI& canvas_rect);
    static void UpdateCursorAt(CanvasWidget& widget, QPoint screen_pt);

    // Traço pesado (canvas_stroke_present.cpp). Fim do traço no motor principal, com a tela
    // acompanhando os carimbos que o fim ainda solta.
    static void EndEngineStroke(CanvasWidget& widget);
    // Se o que `engine` já pintou espera há mais de kStrokePresentIntervalMs, repinta agora.
    static void PresentStampedIfOverdue(CanvasWidget& widget, const BrushEngine& engine);
    // Onde o anel do cursor é desenhado agora, em pixels de tela.
    [[nodiscard]] static QRect CursorRingScreenRectNow(const CanvasWidget& widget);
};

} // namespace Draw
