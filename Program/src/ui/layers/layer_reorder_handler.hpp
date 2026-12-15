#pragma once

#include "../../core/canvas/canvas.hpp"
#include "../../core/history/history_manager.hpp"

namespace Draw {

class LayerPanelWidget;

/**
 * Gerencia reordenação vertical, agrupamento em pastas e drag-and-drop na pilha de camadas.
 */
class LayerReorderHandler {
public:
    static void MoveUp(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history);
    static void MoveDown(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history);
    static void ToggleGroup(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history);
    static void Reorder(
        LayerPanelWidget& panel,
        Canvas& canvas,
        HistoryManager* history,
        int from_idx,
        int to_idx,
        bool drop_below);
};

} // namespace Draw
