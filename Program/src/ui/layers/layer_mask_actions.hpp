#pragma once

#include "../../core/canvas/canvas.hpp"
#include "../../core/history/history_manager.hpp"
#include <QIcon>

class QMenu;

namespace Draw {

class LayerPanelWidget;

// F25 — máscara de camada no painel: criar, criar pela seleção, aplicar, excluir e escolher se o
// pincel pinta nos pixels ou na máscara. Em sala do Draw Coop nada disso vale ainda (a máscara não
// trafega): o painel avisa e não executa.
class LayerMaskActions {
public:
    static void Add(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer);
    static void AddFromSelection(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer);
    static void Remove(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer);
    static void Apply(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer);
    // O pincel passa a pintar na máscara (true) ou nos pixels (false) desta camada.
    static void SetPaintTarget(LayerPanelWidget& panel, Layer* layer, bool on_mask);

    // Itens do menu de contexto de uma camada.
    static void AddMenuActions(QMenu& menu, LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                               Layer* layer);
    // Ícone do botão de máscara na linha da camada; realçado quando o pincel pinta nela.
    [[nodiscard]] static QIcon ChipIcon(bool paint_target, int size_px);
};

} // namespace Draw
