#pragma once

#include "../../tools/stroke_guide.hpp"
#include "canvas_symmetry_handler.hpp"
#include <cstddef>
#include <cstdint>

class QPainter;

namespace Draw {

class CanvasWidget;

// F41c/F41d — a guia do traço no canvas: a ferramenta Régua a desenha e ajusta, os pincéis
// encaixam nela e o overlay a mostra. A guia é da vista (I7): não toca documento nem histórico.

// Raio de acerto das alças da régua e dos pontos de fuga, em px de tela.
inline constexpr double kGuideHandleHitRadiusPx = 9.0;
// Quanto o ponteiro anda (px de tela) antes de o traço escolher a direção, na perspectiva.
inline constexpr double kGuideDecideDistancePx = 6.0;

struct CanvasGuideState {
    StrokeGuide guide;
    GuideSnap snap;                              // encaixe do traço em andamento
    GuideKind last_on_kind = GuideKind::Ruler;   // o tipo que o atalho de ligar/desligar devolve

    // Gesto da ferramenta Régua em andamento.
    enum class Drag : uint8_t { None, NewRuler, RulerA, RulerB, RulerBody, Vanishing };
    Drag drag = Drag::None;
    size_t drag_index = 0;   // ponto de fuga arrastado
    Vec2 drag_start;         // onde a régua nova começou; ao mover a régua, o último ponto do arraste

    CanvasSymmetryState symmetry;   // F41e
};

class CanvasGuideHandler {
public:
    static void SetKind(CanvasWidget& w, GuideKind kind);
    // Desliga a guia, ou religa no último tipo usado.
    static void Toggle(CanvasWidget& w);
    // Põe a régua livre de `a` a `b` e a liga, no lugar da que houver.
    static void PlaceRuler(CanvasWidget& w, Vec2 a, Vec2 b);
    [[nodiscard]] static const StrokeGuide& Guide(const CanvasWidget& w);

    // Ponto do traço já encaixado. Chamado para cada ponto cru, antes de virar StrokePoint.
    [[nodiscard]] static Vec2 SnapStrokePoint(CanvasWidget& w, Vec2 canvas_pos);
    // Fim do traço: devolve o último ponto encaixado e solta o encaixe.
    static Vec2 EndStroke(CanvasWidget& w, Vec2 canvas_pos);

    // Ferramenta Régua. Sempre consomem o evento (a ferramenta nunca pinta).
    static bool HandlePress(CanvasWidget& w, Vec2 canvas_pos);
    static bool HandleMove(CanvasWidget& w, Vec2 canvas_pos);
    static bool HandleRelease(CanvasWidget& w);

    // Desenha a guia com o pintor já em coordenadas de canvas.
    static void DrawOverlay(QPainter& painter, const CanvasWidget& w);
};

} // namespace Draw
