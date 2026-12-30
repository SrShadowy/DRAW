#pragma once

#include "canvas_linework_pieces.hpp"
#include "../../core/history/document_transaction.hpp"
#include "../../core/linework/linework_editing.hpp"
#include "../../core/linework/linework_handles.hpp"
#include <algorithm>
#include <memory>
#include <optional>
#include <vector>

namespace Draw {

inline constexpr float kLineworkDefaultToolWeightPx = 4;

// Estado das ferramentas Linework entre eventos de ponteiro (pertence ao CanvasWidget).
struct LineworkToolState {
    float weight_px = kLineworkDefaultToolWeightPx;   // espessura base dos traços novos e da Weight

    LineworkEraserSettings eraser;

    std::vector<FreehandPoint> freehand;      // Pen: pontos do traço em andamento
    std::vector<ControlNode> pending_nodes;   // Curve/Line: nós já clicados
    std::optional<Vec2> placing_from;         // Curve: onde (na tela) se apertou o último nó, ainda apertado
    bool pulling = false;                     // e já se puxou o bastante para curvar
    struct Tap {
        Vec2 screen_pos{0, 0};
        double time_ms = 0;
    };
    std::optional<Tap> last_tap;              // último toque da caneta, para reconhecer dois seguidos
    Vec2 hover{0, 0};                         // última posição do cursor (prévia e destaque)

    // Arrasto em andamento: Edit/Pressure movem um nó; Weight/Color/Eraser varrem traços.
    // Tudo dentro de UMA transação, que vira um único passo de desfazer ao soltar.
    std::unique_ptr<DocumentTransaction> drag_tx;
    LineworkStrokeId drag_stroke = kInvalidStrokeId;
    size_t drag_node = 0;
    double drag_start_screen_x = 0;
    float drag_start_pressure = kLineworkDefaultPressure;
    std::optional<Vec2> drag_from;            // Edit: onde (na tela) se pegou o nó, até o arraste sair do lugar
    // Edit: o nó escolhido, que mostra as alças de curva; e a alça em arraste.
    struct SelectedNode {
        int layer_id = 0;
        LineworkStrokeId stroke = kInvalidStrokeId;
        size_t node = 0;
    };
    std::optional<SelectedNode> selected;
    std::optional<LineworkSide> drag_side;
    bool drag_smooth = true;                  // a alça do outro lado gira junto
    Vec2 drag_grab{0, 0};                     // Edit: do ponteiro até o nó, para ele não pular ao ser pego
    std::optional<LineworkStroke> moving;     // Edit com Shift: o traço inteiro, como era antes do arraste
    Vec2 moving_from{0, 0};
    LineworkEraserMode gesture_eraser = LineworkEraserMode::WholeStroke;   // decidido ao apertar, com o Ctrl
    std::vector<LineworkEraseWork> erase_works;   // Eraser "só onde passar"
    Vec2 erase_from{0, 0};                        // até onde ela já foi
    // Última posição do ponteiro ainda não aplicada ao nó (Edit/Pressure).
    struct PendingDrag {
        Vec2 canvas_pos{0, 0};
        Vec2 screen_pos{0, 0};
    };
    std::optional<PendingDrag> pending_drag;
    std::vector<LineworkStrokeId> touched;    // traços já afetados neste arrasto (Weight/Color/Eraser)

    void EndPlacing() noexcept {
        placing_from.reset();
        pulling = false;
    }

    void ResetDrag() noexcept {
        drag_side.reset();
        drag_from.reset();
        drag_tx.reset();
        drag_stroke = kInvalidStrokeId;
        drag_node = 0;
        pending_drag.reset();
        touched.clear();
        moving.reset();
        erase_works.clear();
    }
};

// Raio, em pixels de canvas, da borracha "só onde passar". Na tela nunca fica menor que um alvo clicável.
[[nodiscard]] inline double LineworkEraserRadius(const LineworkToolState& state, double zoom) noexcept {
    constexpr double kMinScreenRadiusPx = 3;
    return std::max(state.eraser.size_px / double{2}, kMinScreenRadiusPx / std::max(zoom, ViewState::kMinZoom));
}

} // namespace Draw
