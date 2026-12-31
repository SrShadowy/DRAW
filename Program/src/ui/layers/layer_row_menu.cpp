#include "layer_row_menu.hpp"
#include "../../core/effects/wet_paint_dry.hpp"
#include "layer_panel_widget.hpp"
#include "layer_batch_actions.hpp"
#include "layer_clipboard.hpp"
#include "layer_mask_actions.hpp"
#include "../theme/project/layer_panel_theme.hpp"
#include "../common/ui_text.hpp"
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QCursor>

namespace Draw {

namespace {

void AddContextGroupingActions(
    QMenu& menu,
    LayerPanelWidget& panel,
    Layer* layer,
    bool multi) {
    if (multi) {
        menu.addAction(UiText::tr("Agrupar / Desagrupar Selecionadas"), &panel, [&panel]() {
            panel.OnGroupToggleClicked();
        });
    } else if (layer->ParentFolderId() != 0) {
        menu.addAction(UiText::tr("Remover do Grupo (Tornar Raiz)"), &panel, [&panel, layer]() {
            layer->SetParentFolderId(0);
            panel.RefreshList();
            emit panel.layerChanged();
        });
    } else if (layer->Type() != LayerType::Folder) {
        menu.addAction(UiText::tr("Mover para Novo Grupo"), &panel, [&panel]() {
            panel.OnGroupToggleClicked();
        });
    }
}

} // namespace

void LayerRowMenu::ShowColorTagMenu(
    LayerPanelWidget& panel,
    Canvas& canvas,
    Layer* layer,
    const QPoint& pos) {
    if (!layer) {
        return;
    }

    QMenu menu(&panel);
    menu.setStyleSheet(ThemeProject::LayerPanelTheme::ContextMenuStyle());

    struct TagOpt {
        const char* name;
        uint32_t color;
    };

    const TagOpt tags[] = {
        {QT_TRANSLATE_NOOP("Draw::UiText", "Nenhuma"), 0},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Vermelho"), 0xFFE74C3C},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Laranja"), 0xFFE67E22},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Amarelo"), 0xFFF1C40F},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Verde"), 0xFF2ECC71},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Azul"), 0xFF3498DB},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Roxo"), 0xFF9B59B6},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Rosa"), 0xFFE91E63},
        {QT_TRANSLATE_NOOP("Draw::UiText", "Cinza"), 0xFF7F8C8D}
    };

    for (const auto& t : tags) {
        QPixmap swatch(12, 12);
        if (t.color != 0) {
            swatch.fill(QColor(t.color));
        } else {
            swatch.fill(Qt::transparent);
            QPainter sp(&swatch);
            sp.setPen(QColor(120, 120, 130));
            sp.drawRect(0, 0, 11, 11);
        }

        menu.addAction(QIcon(swatch), UiText::tr(t.name), &panel, [&panel, &canvas, layer, c = t.color]() {
            LayerBatchActions::ApplyColorTag(panel, canvas, layer, c);
        });
    }
    menu.exec(pos);
}

void LayerRowMenu::ShowContextMenu(
    LayerPanelWidget& panel,
    Canvas& canvas,
    HistoryManager* history,
    const QPoint& pos,
    QListWidget& list_layers) {
    QListWidgetItem* item = list_layers.itemAt(pos);
    if (!item) {
        return;
    }

    const size_t idx = static_cast<size_t>(item->data(Qt::UserRole).toInt());
    Layer* layer = canvas.GetLayer(idx);
    if (!layer) {
        return;
    }

    if (!panel.SelectionState().IsSelected(layer->Id())) {
        panel.HandleLayerClick(idx, Qt::NoModifier);
    }

    const size_t sel_count = panel.SelectionState().Count();
    const bool multi = (sel_count > 1);

    QMenu menu(&panel);
    menu.setStyleSheet(ThemeProject::LayerPanelTheme::ContextMenuStyle());

    if (!multi) {
        menu.addAction(UiText::tr("Renomear Camada..."), &panel, [&panel, layer]() {
            panel.PromptRenameLayer(layer);
        });
    }
    menu.addAction(UiText::tr("Etiqueta de Cor..."), &panel, [&panel, &canvas, layer]() {
        ShowColorTagMenu(panel, canvas, layer, QCursor::pos());
    });
    const bool lock = !layer->IsLocked();
    menu.addAction(lock ? UiText::tr("Travar Camada") : UiText::tr("Destravar Camada"), &panel,
                   [&panel, &canvas, history, layer, lock]() {
        LayerBatchActions::ApplyLocked(panel, canvas, history, layer, lock);
    });
    menu.addSeparator();

    AddContextGroupingActions(menu, panel, layer, multi);

    menu.addAction(UiText::tr("Copiar Camada\tCtrl+C"), &panel, [&canvas]() {
        LayerClipboard::Copy(canvas);
    });
    menu.addAction(
        multi ? UiText::tr("Duplicar Camadas (%1)").arg(sel_count) : UiText::tr("Duplicar Camada"),
        &panel,
        [&panel, &canvas, history, layer]() {
            if (panel.CoopRequestsDuplicate(layer)) return;
            LayerBatchActions::DuplicateLayers(panel, canvas, history, layer);
        });

    if (!multi) {
        menu.addAction(UiText::tr("Mesclar Abaixo"), &panel, [&panel]() {
            panel.OnMergeDownClicked();
        });
    }
    menu.addAction(
        multi ? UiText::tr("Excluir Camadas (%1)").arg(sel_count) : UiText::tr("Excluir Camada"),
        &panel,
        [&panel]() {
            panel.OnDeleteLayerClicked();
        });

    if (!multi) {
        LayerMaskActions::AddMenuActions(menu, panel, canvas, history, layer);   // F25
    }
    AddDryPaintActions(menu, panel, canvas, history, layer);
    AddCoopTransferMenu(menu, panel, layer, multi);
    menu.exec(list_layers.mapToGlobal(pos));
}

void LayerRowMenu::AddDryPaintActions(QMenu& menu, LayerPanelWidget& panel, Canvas& canvas,
                                      HistoryManager* history, const Layer* layer) {
    // F21h: a umidade é do Host e não tem mensagem própria no coop; na sala, seca só com o tempo.
    const auto& coop = panel.CoopHooks();
    if (!history || (coop.in_session && coop.in_session())) {
        return;
    }
    const int layer_id = layer->Id();
    const auto dry = [&panel, &canvas, history](int target) {
        if (DryWetPaint(canvas, *history, target)) {
            emit panel.layerMetadataChanged();
        }
    };
    menu.addSeparator();
    QAction* dry_layer = menu.addAction(UiText::tr("Secar Tinta da Camada"), &panel, [dry, layer_id]() { dry(layer_id); });
    dry_layer->setEnabled(HasWetPaint(canvas, layer_id));
    QAction* dry_all = menu.addAction(UiText::tr("Secar Tinta de Todas"), &panel, [dry]() { dry(kDryAllLayers); });
    dry_all->setEnabled(HasWetPaint(canvas, kDryAllLayers));
}

void LayerRowMenu::AddCoopTransferMenu(QMenu& menu, LayerPanelWidget& panel, const Layer* layer, bool multi) {
    // Draw Coop (§6b): so o anfitriao passa uma camada a outro participante.
    const auto& coop = panel.CoopHooks();
    if (multi || !coop.transfer_targets || !coop.transfer) {
        return;
    }
    const auto targets = coop.transfer_targets();
    if (targets.empty()) {
        return;
    }
    menu.addSeparator();
    QMenu* sub = menu.addMenu(UiText::tr("Passar camada para"));
    const int layer_id = layer->Id();
    for (const auto& [peer_id, nick] : targets) {
        sub->addAction(nick, &panel, [&panel, layer_id, peer = peer_id]() {
            panel.CoopHooks().transfer(layer_id, peer);
        });
    }
}

} // namespace Draw
