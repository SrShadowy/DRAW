#pragma once

#include "../../brush/stroke_point.hpp"
#include "../../tools/ruler_edit.hpp"
#include "../../tools/stroke_guide.hpp"
#include "canvas_symmetry_handler.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>

class QPainter;

namespace Draw {

class CanvasWidget;

// F41c/F41d — a guia do traço no canvas: a ferramenta Régua a desenha e ajusta, os pincéis
// encaixam nela e o overlay a mostra. A guia é da vista (I7): não toca documento nem histórico.

// Quanto o ponteiro anda (px de tela) até um clique na régua virar arraste.
inline constexpr double kGuideClickSlackPx = 4.0;
// Raio de acerto das alças da régua e dos pontos de fuga, em px de tela.
inline constexpr double kGuideHandleHitRadiusPx = 9.0;
// Quanto o ponteiro anda (px de tela) antes de o traço escolher a direção, na perspectiva.
inline constexpr double kGuideDecideDistancePx = 6.0;

struct CanvasGuideState {
    StrokeGuide guide;
    GuideSnap snap;                              // encaixe do traço em andamento
    GuideKind last_on_kind = GuideKind::Ruler;   // o tipo que o atalho de ligar/desligar devolve

    // Gesto da ferramenta Régua em andamento: numa régua, ou num ponto de fuga.
    RulerEdit ruler_edit;
    std::optional<size_t> dragged_vanishing;

    // Traço em andamento na elipse ou na curva: o último ponto entregue e o nível do estabilizador
    // a devolver no fim.
    StrokePoint path_last;
    std::optional<int> held_stabilizer;

    CanvasSymmetryState symmetry;   // F41e
};

class CanvasGuideHandler {
public:
    static void SetKind(CanvasWidget& w, GuideKind kind);
    // Desliga a guia, ou religa no último tipo usado.
    static void Toggle(CanvasWidget& w);
    // Acrescenta uma régua livre de `a` a `b` e a liga.
    static void PlaceRuler(CanvasWidget& w, Vec2 a, Vec2 b);
    // F41g: a régua debaixo do ponteiro, com a ferramenta Régua na mão.
    [[nodiscard]] static std::optional<size_t> RulerAt(const CanvasWidget& w, Vec2 canvas_pos);
    static void RemoveRuler(CanvasWidget& w, size_t index);
    static void RemoveSelectedRuler(CanvasWidget& w);
    static void RemoveAllRulers(CanvasWidget& w);
    [[nodiscard]] static const StrokeGuide& Guide(const CanvasWidget& w);

    // Ponto do traço já encaixado. Chamado para cada ponto cru, antes de virar StrokePoint.
    [[nodiscard]] static Vec2 SnapStrokePoint(CanvasWidget& w, Vec2 canvas_pos);
    // F41d, elipse e curva: o traço corre com o estabilizador desligado. Ele puxa em linha reta até
    // o ponteiro e cortaria a curva por dentro. Sem essas guias, as duas não fazem nada.
    static void BeginPathStroke(CanvasWidget& w, const StrokePoint& first);
    static void EndPathStroke(CanvasWidget& w);
    // Fim do traço: devolve o último ponto encaixado e solta o encaixe.
    static Vec2 EndStroke(CanvasWidget& w, Vec2 canvas_pos);

    // Ferramenta Régua. Sempre consomem o evento (a ferramenta nunca pinta).
    static bool HandlePress(CanvasWidget& w, Vec2 canvas_pos);
    static bool HandleMove(CanvasWidget& w, Vec2 canvas_pos);
    static bool HandleRelease(CanvasWidget& w);

    // Desenha a guia com o pintor já em coordenadas de canvas.
    static void DrawOverlay(QPainter& painter, const CanvasWidget& w);

private:
    // A guia mudou fora do painel: repinta e, se o tipo já não é `before`, avisa.
    static void GuideChanged(CanvasWidget& w, GuideKind before);
};

} // namespace Draw
