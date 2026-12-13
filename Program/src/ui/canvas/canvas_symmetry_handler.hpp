#pragma once

#include "../../brush/brush_engine.hpp"
#include "../../tools/stroke_symmetry.hpp"
#include <memory>
#include <vector>

class QPainter;

namespace Draw {

class Canvas;
class CanvasWidget;

// F41e — simetria do traço no canvas. Cada cópia é pintada por um motor de pincel próprio (o motor
// guarda o estado de um traço só), alimentado com os pontos do original transformados, sempre na
// mesma ordem: o original e depois cada cópia. O gesto inteiro é um passo de desfazer.
// Em sala do Draw Coop a simetria não vale (o anfitrião refaz só o traço original): avisa e pinta
// só o original.

// Espelho livre: a alça do ângulo fica a esta distância do centro (px de tela), sobre a 1ª linha.
inline constexpr double kSymmetryAngleHandleDistancePx = 70.0;

struct CanvasSymmetryState {
    SymmetrySettings settings;
    SymmetryMode last_on_mode = SymmetryMode::LeftRight;   // o que o atalho de ligar/desligar devolve
    const Canvas* centered_for = nullptr;   // documento para o qual o centro foi posto no meio
    // Alça que a ferramenta Régua está arrastando: o centro, ou o ângulo do espelho livre.
    enum class Drag : uint8_t { None, Center, Angle };
    Drag drag = Drag::None;

    std::vector<std::unique_ptr<BrushEngine>> engines;   // um por cópia; reaproveitados entre traços
    std::vector<SymmetryCopy> stroke_copies;             // cópias do traço em andamento (vazio = nenhuma)
    int stroke_layer_id = 0;                             // camada do traço em andamento
};

class CanvasSymmetryHandler {
public:
    static void SetMode(CanvasWidget& w, SymmetryMode mode, int radial_count);
    // Modo, traços do radial, linhas e ângulo do espelho livre de uma vez (o centro de `settings`
    // é ignorado: quem manda nele é a alça no canvas).
    static void Apply(CanvasWidget& w, const SymmetrySettings& settings);
    // Desliga a simetria, ou religa no último modo usado.
    static void Toggle(CanvasWidget& w);
    [[nodiscard]] static const SymmetrySettings& Settings(CanvasWidget& w);

    // Traço: chamados logo depois do passo correspondente do motor principal.
    static void BeginStroke(CanvasWidget& w, const StrokePoint& first);
    static void UpdateStroke(CanvasWidget& w, const StrokePoint& point);
    static void StepCatchUp(CanvasWidget& w);
    // true = o traço tinha cópias.
    static bool EndStroke(CanvasWidget& w);
    [[nodiscard]] static bool StrokeHasCopies(const CanvasWidget& w);

    // Ferramenta Régua: a alça do centro e, no espelho livre, a do ângulo. true = o evento era delas.
    static bool HandlePress(CanvasWidget& w, Vec2 canvas_pos);
    static bool HandleMove(CanvasWidget& w, Vec2 canvas_pos);
    static bool HandleRelease(CanvasWidget& w);

    // Desenha os eixos com o pintor já em coordenadas de canvas.
    static void DrawOverlay(QPainter& painter, CanvasWidget& w);

private:
    // Põe o centro no meio da folha quando o documento é outro.
    static void EnsureCenter(CanvasWidget& w);
    // Onde fica a alça do ângulo do espelho livre, em px de canvas.
    [[nodiscard]] static Vec2 AngleHandle(const CanvasWidget& w);
    // Entrega ao desfazer os retratos dos ladrilhos que `engine` tocou até aqui.
    static void AdoptOldTiles(CanvasWidget& w, const BrushEngine& engine);
    // Leva para a tela e para o desfazer o que o último passo da cópia `engine` pintou.
    static void Collect(CanvasWidget& w, const BrushEngine& engine);
    [[nodiscard]] static StrokePoint Mapped(const CanvasWidget& w, const SymmetryCopy& copy, const StrokePoint& point);
};

} // namespace Draw
