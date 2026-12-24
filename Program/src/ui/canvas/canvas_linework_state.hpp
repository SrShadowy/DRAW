#pragma once

#include "../../core/history/document_transaction.hpp"
#include "../../core/linework/linework_editing.hpp"
#include <memory>
#include <optional>
#include <vector>

namespace Draw {

inline constexpr float kLineworkDefaultToolWeightPx = 4;

// Estado das ferramentas Linework entre eventos de ponteiro (pertence ao CanvasWidget).
struct LineworkToolState {
    float weight_px = kLineworkDefaultToolWeightPx;   // espessura base dos traços novos e da Weight

    bool erase_segment = false;                       // Eraser: só o trecho entre dois nós, não o traço

    std::vector<FreehandPoint> freehand;      // Pen: pontos do traço em andamento
    std::vector<ControlNode> pending_nodes;   // Curve/Line: nós já clicados
    Vec2 hover{0, 0};                         // última posição do cursor (prévia e destaque)

    // Arrasto em andamento: Edit/Pressure movem um nó; Weight/Color/Eraser varrem traços.
    // Tudo dentro de UMA transação, que vira um único passo de desfazer ao soltar.
    std::unique_ptr<DocumentTransaction> drag_tx;
    LineworkStrokeId drag_stroke = kInvalidStrokeId;
    size_t drag_node = 0;
    double drag_start_screen_x = 0;
    float drag_start_pressure = kLineworkDefaultPressure;
    // Última posição do ponteiro ainda não aplicada ao nó (Edit/Pressure).
    struct PendingDrag {
        Vec2 canvas_pos{0, 0};
        double screen_x = 0;
    };
    std::optional<PendingDrag> pending_drag;
    std::vector<LineworkStrokeId> touched;    // traços já afetados neste arrasto (Weight/Color/Eraser)

    void ResetDrag() noexcept {
        drag_tx.reset();
        drag_stroke = kInvalidStrokeId;
        drag_node = 0;
        pending_drag.reset();
        touched.clear();
    }
};

} // namespace Draw
