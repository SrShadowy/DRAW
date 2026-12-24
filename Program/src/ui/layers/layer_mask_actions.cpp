#include "layer_mask_actions.hpp"
#include "layer_panel_widget.hpp"
#include "../../core/layers/layer_mask.hpp"
#include <QMenu>

namespace Draw {

namespace {

// Clicar na máscara de outra camada também a torna a ativa: é nela que o pincel vai pintar.
void ActivateLayer(LayerPanelWidget& panel, const Canvas& canvas, const Layer* layer) {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        if (canvas.GetLayer(i) == layer && i != canvas.ActiveLayerIndex()) {
            panel.HandleLayerClick(i, Qt::NoModifier);
        }
    }
}

} // namespace

bool LayerMaskActions::Run(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, const Layer* layer,
                           Operation operation) {
    if (!history || !layer) {
        return false;
    }
    const LayerPanelWidget::CoopLayerHooks& room = panel.CoopHooks();
    const bool in_room = room.in_session && room.in_session();
    if (in_room && room.allow_edit && !room.allow_edit(layer->Id())) {
        return false;
    }
    if (!operation(canvas, *history, layer->Id())) {
        return false;
    }
    if (in_room && room.mask_edited && !history->UndoItems().empty()) {
        room.mask_edited(history->UndoItems().back());
    }
    panel.RefreshList();
    emit panel.layerAppearanceChanged();
    return true;
}

void LayerMaskActions::Add(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer) {
    if (Run(panel, canvas, history, layer, &LayerMaskOps::Add)) {
        SetPaintTarget(panel, layer, true);   // quem cria a máscara quer pintar nela
    }
}

void LayerMaskActions::AddHidingAll(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer) {
    if (Run(panel, canvas, history, layer, &LayerMaskOps::AddHidingAll)) {
        SetPaintTarget(panel, layer, true);
    }
}

void LayerMaskActions::AddFromSelection(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                                        Layer* layer) {
    Run(panel, canvas, history, layer, &LayerMaskOps::AddFromSelection);
}

void LayerMaskActions::Remove(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer) {
    Run(panel, canvas, history, layer, &LayerMaskOps::Remove);
}

void LayerMaskActions::Apply(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer) {
    Run(panel, canvas, history, layer, &LayerMaskOps::Apply);
}

void LayerMaskActions::SetActive(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer,
                                 bool active) {
    Run(panel, canvas, history, layer, active ? &LayerMaskOps::Activate : &LayerMaskOps::Deactivate);
}

void LayerMaskActions::SetPaintTarget(LayerPanelWidget& panel, Layer* layer, bool on_mask) {
    if (!layer || !layer->HasMask() || layer->PaintsOnMask() == on_mask) {
        return;
    }
    layer->SetMaskPaintTarget(on_mask);
    panel.RefreshList();
}

void LayerMaskActions::SetView(LayerPanelWidget& panel, Layer* layer, MaskView view, bool on) {
    if (!panel.MaskHooks().set_view) {
        return;
    }
    if (on) {
        SetPaintTarget(panel, layer, true);
    }
    panel.MaskHooks().set_view(view, on);
}

void LayerMaskActions::OnChipClicked(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer,
                                     Qt::KeyboardModifiers mods) {
    if (mods & Qt::ShiftModifier) {
        SetActive(panel, canvas, history, layer, !layer->IsMaskActive());
        return;
    }
    const bool was_active_layer = canvas.ActiveLayer() == layer;
    ActivateLayer(panel, canvas, layer);
    const LayerMaskHooks& hooks = panel.MaskHooks();
    if ((mods & Qt::AltModifier) && hooks.is_view_on) {
        const bool showing = was_active_layer && layer->PaintsOnMask() && hooks.is_view_on(MaskView::OnlyMask);
        SetView(panel, layer, MaskView::OnlyMask, !showing);
        return;
    }
    SetPaintTarget(panel, layer, !was_active_layer || !layer->PaintsOnMask());
}

void LayerMaskActions::AddMenuActions(QMenu& menu, LayerPanelWidget& panel, Canvas& canvas,
                                      HistoryManager* history, Layer* layer) {
    if (!history || !layer || layer->IsLinework()) {
        return;
    }
    menu.addSeparator();
    QMenu* sub = menu.addMenu(layer->Type() == LayerType::Folder ? "Máscara de Pasta" : "Máscara de Camada");
    const bool accepts = LayerMaskOps::Accepts(layer);
    const bool has_selection = canvas.GetSelection().HasSelection();
    const auto add = [&](const char* text, bool enabled, auto action) {
        QAction* item = sub->addAction(text, &panel, std::move(action));
        item->setEnabled(enabled);
        return item;
    };
    const auto add_operation = [&](const char* text, bool enabled, Operation operation) {
        add(text, enabled, [&panel, &canvas, history, layer, operation]() {
            Run(panel, canvas, history, layer, operation);
        });
    };

    if (!layer->HasMask()) {
        add("Criar Mostrando Tudo", accepts, [&panel, &canvas, history, layer]() { Add(panel, canvas, history, layer); });
        add("Criar Escondendo Tudo", accepts,
            [&panel, &canvas, history, layer]() { AddHidingAll(panel, canvas, history, layer); });
        add_operation("Criar da Seleção", accepts && has_selection, &LayerMaskOps::AddFromSelection);
        return;
    }

    const auto add_toggle = [&](const char* text, bool on, bool enabled, auto action) {
        QAction* item = add(text, enabled, std::move(action));
        item->setCheckable(true);
        item->setChecked(on);
    };
    add_toggle("Pintar na Máscara", layer->PaintsOnMask(), true,
               [&panel, layer]() { SetPaintTarget(panel, layer, !layer->PaintsOnMask()); });
    if (const auto& is_on = panel.MaskHooks().is_view_on; is_on && canvas.ActiveLayer() == layer) {
        const bool painting = layer->PaintsOnMask();
        for (const auto& [text, view] : {std::pair{"Mostrar em Vermelho no Desenho", MaskView::Tint},
                                         std::pair{"Ver Só a Máscara", MaskView::OnlyMask}}) {
            const bool shown = painting && is_on(view);
            add_toggle(text, shown, true, [&panel, layer, view, shown]() { SetView(panel, layer, view, !shown); });
        }
    }
    sub->addSeparator();
    add_operation(layer->IsMaskActive() ? "Desativar" : "Ativar", accepts,
                  layer->IsMaskActive() ? &LayerMaskOps::Deactivate : &LayerMaskOps::Activate);
    add_operation("Inverter", accepts, &LayerMaskOps::Invert);
    add_operation("Esconder a Seleção", accepts && has_selection, &LayerMaskOps::HideSelection);
    add_operation("Mostrar a Seleção", accepts && has_selection, &LayerMaskOps::RevealSelection);
    if (panel.MaskHooks().select) {
        add("Selecionar o que Aparece", true, [&panel, &canvas, layer]() {
            panel.MaskHooks().select(LayerMaskOps::ShownSelection(canvas, *layer));
        });
    }
    sub->addSeparator();
    if (layer->Type() != LayerType::Folder) {   // pasta não tem pixels onde unir
        add_operation("Aplicar (Unir à Camada)", accepts, &LayerMaskOps::Apply);
    }
    add_operation("Excluir", accepts, &LayerMaskOps::Remove);
}

} // namespace Draw
