#pragma once

#include "../../brush/brush_engine.hpp"
#include "../../tools/stroke_symmetry.hpp"
#include <cstddef>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

class QPainter;

namespace Draw {

class Canvas;
class CanvasWidget;

// F41e — simetria do traço no canvas. Cada cópia é pintada por um motor de pincel próprio (o motor
// guarda o estado de um traço só), alimentado com os pontos do original transformados, sempre na
// mesma ordem: o original e depois cada cópia. O gesto inteiro é um passo de desfazer.
// Em sala do Draw Coop (F41f) as cópias vão junto com o traço: o anfitrião refaz o original e cada
// cópia na mesma ordem, e o gesto inteiro é um commit só (um desfazer na sala).

// Espelho livre: a alça do ângulo fica a esta distância do centro (px de tela), sobre a 1ª linha.
inline constexpr double kSymmetryAngleHandleDistancePx = 70.0;

struct CanvasSymmetryState {
    SymmetrySettings settings;
    SymmetryMode last_on_mode = SymmetryMode::LeftRight;   // o que o atalho de ligar/desligar devolve
    const Canvas* centered_for = nullptr;   // documento para o qual o centro foi posto no meio
    Vec2 sheet_middle;                      // o meio da folha desse documento
    // O que a ferramenta Régua está arrastando: o centro, o ângulo do espelho livre, ou uma linha
    // solta (mover, girar, ou desenhar uma nova a partir de `line_start`).
    enum class Drag : uint8_t { None, Center, Angle, LineMove, LineTurn, LineNew };
    Drag drag = Drag::None;
    size_t selected_line = 0;   // linha solta escolhida: a última criada ou pega
    Vec2 line_start;

    std::vector<std::unique_ptr<BrushEngine>> engines;   // um por cópia; reaproveitados entre traços
    std::vector<SymmetryCopy> stroke_copies;             // cópias do traço em andamento (vazio = nenhuma)
    int stroke_layer_id = 0;                             // camada do traço em andamento
    // Draw Coop: o traço com cópias em andamento é de uma sala, e os retratos dos ladrilhos de
    // antes do gesto inteiro (original e cópias), que a sala acompanha e recebe no fim do traço.
    bool room_stroke = false;
    std::unordered_map<uint64_t, TilePtr> room_old_tiles;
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

    // F41g, linhas soltas (canvas_symmetry_lines.cpp). Tirar a última desliga a simetria.
    static void AddLooseLine(CanvasWidget& w);
    static void RemoveLooseLine(CanvasWidget& w, size_t index);
    static void RemoveSelectedLooseLine(CanvasWidget& w);
    // A linha debaixo do ponteiro, com a ferramenta Régua na mão.
    [[nodiscard]] static std::optional<size_t> LooseLineAt(const CanvasWidget& w, Vec2 canvas_pos);

    // Traço: chamados logo depois do passo correspondente do motor principal.
    static void BeginStroke(CanvasWidget& w, const StrokePoint& first);
    static void UpdateStroke(CanvasWidget& w, const StrokePoint& point);
    static void StepCatchUp(CanvasWidget& w);
    // true = o traço tinha cópias.
    static bool EndStroke(CanvasWidget& w);
    [[nodiscard]] static bool StrokeHasCopies(const CanvasWidget& w);
    // Draw Coop: as cópias do traço em andamento, como vão para a sala (vazio = traço comum).
    [[nodiscard]] static StrokeCopies RoomCopies(const CanvasWidget& w);
    // Draw Coop: os retratos do gesto inteiro; nullptr = não é um traço com cópias numa sala.
    [[nodiscard]] static const std::unordered_map<uint64_t, TilePtr>* RoomOldTiles(const CanvasWidget& w);
    // Draw Coop: depois de a sala receber o fim do traço, os retratos não ficam presos aqui.
    static void ReleaseRoomTiles(CanvasWidget& w);

    // Ferramenta Régua: a alça do centro e, no espelho livre, a do ângulo. true = o evento era delas.
    static bool HandlePress(CanvasWidget& w, Vec2 canvas_pos);
    static bool HandleMove(CanvasWidget& w, Vec2 canvas_pos);
    static bool HandleRelease(CanvasWidget& w);

    // Desenha os eixos com o pintor já em coordenadas de canvas.
    static void DrawOverlay(QPainter& painter, CanvasWidget& w);

private:
    static bool PressLooseLines(CanvasWidget& w, Vec2 canvas_pos);
    static void MoveLooseLine(CanvasWidget& w, Vec2 canvas_pos);
    static void DrawLooseLines(QPainter& painter, const CanvasWidget& w, double handle_radius);
    // Põe o centro no meio da folha quando o documento é outro. As linhas soltas ficam onde estavam
    // em relação ao meio.
    static void EnsureCenter(CanvasWidget& w);
    // Onde fica a alça do ângulo do espelho livre, em px de canvas.
    [[nodiscard]] static Vec2 AngleHandle(const CanvasWidget& w);
    // Entrega ao desfazer os retratos dos ladrilhos que `engine` tocou até aqui.
    static void AdoptOldTiles(CanvasWidget& w, const BrushEngine& engine);
    // Leva para a tela e para o desfazer o que o último passo da cópia `engine` pintou.
    static void Collect(CanvasWidget& w, const BrushEngine& engine);
};

} // namespace Draw
