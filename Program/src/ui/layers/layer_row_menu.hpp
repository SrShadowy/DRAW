#pragma once

#include <QPoint>
#include <QListWidget>
#include <QMenu>
#include "../../core/canvas/canvas.hpp"
#include "../../core/history/history_manager.hpp"

namespace Draw {

class LayerPanelWidget;

/**
 * Constrói e exibe menus contextuais de camada e etiquetas de cor no LayerPanelWidget.
 */
class LayerRowMenu {
public:
    static void ShowColorTagMenu(
        LayerPanelWidget& panel,
        Canvas& canvas,
        Layer* layer,
        const QPoint& pos);
    static void ShowContextMenu(
        LayerPanelWidget& panel,
        Canvas& canvas,
        HistoryManager* history,
        const QPoint& pos,
        QListWidget& list_layers);

private:
    static void AddCoopTransferMenu(QMenu& menu, LayerPanelWidget& panel, const Layer* layer, bool multi);
    static void AddDryPaintActions(QMenu& menu, LayerPanelWidget& panel, Canvas& canvas,
                                   HistoryManager* history, const Layer* layer);
};

} // namespace Draw
