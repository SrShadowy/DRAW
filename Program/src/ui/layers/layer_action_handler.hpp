#pragma once

#include "../../core/canvas/canvas.hpp"
#include "../../core/history/history_manager.hpp"

namespace Draw {

class LayerPanelWidget;

class LayerActionHandler {
public:
    // `type`: Raster ou VectorLinework (Folder tem AddFolder).
    static void NewLayer(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                         LayerType type = LayerType::Raster);
    static void AddFolder(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history);
    static void MergeDown(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history);
    // F52: Mesclar visíveis (flatten = false) ou Achatar imagem (true). Um passo de desfazer.
    static void MergeShown(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, bool flatten);
    static void DeleteLayer(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history);
};

} // namespace Draw
