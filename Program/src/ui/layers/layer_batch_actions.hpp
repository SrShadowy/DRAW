#pragma once

#include "../../core/canvas/canvas.hpp"
#include "../../core/history/history_manager.hpp"
#include <vector>

namespace Draw {

class LayerPanelWidget;

// Ações em lote sobre propriedades e metadados de múltiplas camadas selecionadas.
class LayerBatchActions {
public:
    static void ApplyVisibility(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                                Layer* clicked_layer, bool new_visible);
    // Camada travada não aceita tinta, mover nem transformar.
    static void ApplyLocked(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                            Layer* clicked_layer, bool locked);
    static void ApplyOpacity(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, int value);
    // A escolha do seletor de modo: um BlendMode ou LayerPropertyBar::kPassThroughFolder.
    static void ApplyBlendChoice(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, int choice);
    static void ApplyBlendMode(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, BlendMode new_mode);
    // As pastas escolhidas deixam de isolar o conteúdo ("Passar através").
    static void ApplyPassThrough(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history);
    static void ApplyClipping(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, bool checked);
    static void ApplyLockAlpha(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, bool checked);
    // F23c: marca/desmarca as camadas selecionadas como referência do balde (pastas ficam de fora).
    static void ApplyReference(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, bool checked);
    static void ApplyLayerColorEnabled(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, bool checked);
    static void ApplyLayerColor(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                                Color32 main_col, Color32 sub_col);
    // Contorno de grupo: um passo de desfazer por pasta, sem tocar nos pixels.
    static void ApplyBorder(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                            const BorderEffect& border);
    static void ApplyColorTag(LayerPanelWidget& panel, Canvas& canvas, Layer* clicked_layer, uint32_t color_tag);
    static void DuplicateLayers(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* clicked_layer);
};

} // namespace Draw
