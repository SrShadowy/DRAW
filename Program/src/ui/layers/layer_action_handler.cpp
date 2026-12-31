#include "layer_action_handler.hpp"
#include "layer_panel_widget.hpp"
#include "../../render/layer_merge.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include "../../core/layers/layer_tree.hpp"
#include "../common/ui_text.hpp"

namespace Draw {

QString LayerActionHandler::MergeDownRefusal(const Canvas& canvas) {
    const size_t index = canvas.ActiveLayerIndex();
    if (index == 0 || index >= canvas.LayerCount()) {
        return UiText::tr("Não há camada abaixo para mesclar.");
    }
    if (canvas.GetLayer(index)->Type() == LayerType::Folder) {
        return UiText::tr("Uma pasta não pode ser mesclada com a camada de baixo.");
    }
    if (canvas.GetLayer(index - 1)->Type() == LayerType::Folder) {
        return UiText::tr("Não dá para mesclar: o item de baixo é uma pasta.");
    }
    if (canvas.GetLayer(index - 1)->IsLinework()) {
        return UiText::tr("Não dá para mesclar: a camada de baixo é Linework e guarda só os traços.");
    }
    // Por último: destravar só adianta se o resto deixa mesclar.
    if (IsLayerLocked(canvas, *canvas.GetLayer(index)) || IsLayerLocked(canvas, *canvas.GetLayer(index - 1))) {
        return UiText::tr("Não dá para mesclar: uma das duas camadas, ou uma pasta em volta delas, está travada.");
    }
    return {};
}

void LayerActionHandler::NewLayer(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, LayerType type) {
    Layer* active = canvas.ActiveLayer();
    const size_t active_idx = canvas.ActiveLayerIndex();
    size_t insert_idx = active_idx;
    int parent_id = 0;

    if (active) {
        if (active->Type() == LayerType::Folder) {
            parent_id = active->Id();
            insert_idx = active_idx;
        } else {
            parent_id = active->ParentFolderId();
            insert_idx = active_idx + 1;
        }
    }

    const std::string prefix = (type == LayerType::VectorLinework) ? "Linework " : TranslateUiText("Draw::UiText", "Camada ");
    auto layer = std::make_shared<Layer>(prefix + std::to_string(canvas.LayerCount() + 1), type);
    layer->SetId(canvas.NextLayerId());
    if (parent_id != 0) {
        layer->SetParentFolderId(parent_id);
    }

    canvas.InsertLayer(insert_idx, layer);
    if (history) {
        history->RecordAddLayer(insert_idx, layer);
    }
    panel.SelectionState().SelectSingle(layer->Id());
    panel.RefreshList();
    emit panel.layerChanged();
}

void LayerActionHandler::AddFolder(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history) {
    size_t insert_idx = canvas.ActiveLayerIndex() + 1;
    if (insert_idx > canvas.LayerCount()) {
        insert_idx = canvas.LayerCount();
    }
    auto folder = std::make_shared<Layer>(
        TranslateUiText("Draw::UiText", "Grupo ") + std::to_string(canvas.LayerCount() + 1), LayerType::Folder);
    folder->SetId(canvas.NextLayerId());
    canvas.InsertLayer(insert_idx, folder);
    if (history) {
        history->RecordAddLayer(insert_idx, folder);
    }
    panel.SelectionState().SelectSingle(folder->Id());
    panel.RefreshList();
    emit panel.layerChanged();
}

void LayerActionHandler::MergeDown(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history) {
    const size_t idx = canvas.ActiveLayerIndex();
    if (idx == 0 || idx >= canvas.LayerCount()) {
        return;
    }

    LayerPtr upper = canvas.GetLayer(idx)->Clone();
    LayerPtr lower = canvas.GetLayer(idx - 1)->Clone();
    if (canvas.MergeLayerDown(idx) == Status::Success) {
        if (history) {
            history->RecordMergeDown(upper, lower);
        }
        Layer* new_active = canvas.ActiveLayer();
        panel.SelectionState().SelectSingle(new_active ? new_active->Id() : 0);
        panel.RefreshList();
        emit panel.layerChanged();
    }
}

void LayerActionHandler::MergeShown(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, bool flatten) {
    // Numa sala do Draw Coop vira pedido ao Host: a camada nova chega com a resposta (F52).
    const auto& hooks = panel.CoopHooks();
    if (hooks.in_session && hooks.in_session() && hooks.merge_shown) {
        hooks.merge_shown(flatten);
        return;
    }
    if (!MergeLayers(canvas, history, flatten ? MergeScope::Flatten : MergeScope::Visible)) {
        emit panel.actionRefused(flatten ? UiText::tr("Nada para achatar: a imagem já é uma camada só, ou não há camada visível.")
                                        : UiText::tr("Mesclar Visíveis precisa de pelo menos duas camadas visíveis."));
        return;
    }
    const Layer* merged = canvas.ActiveLayer();
    panel.SelectionState().SelectSingle(merged ? merged->Id() : 0);
    panel.RefreshList();
    emit panel.layerChanged();
}

void LayerActionHandler::DeleteLayer(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history) {
    if (canvas.LayerCount() <= 1) {
        return;
    }

    std::vector<size_t> indices = panel.SelectionState().SelectedIndicesAscending(canvas);
    if (indices.empty()) {
        indices.push_back(canvas.ActiveLayerIndex());
    }

    bool removed_any = false;
    for (auto it = indices.rbegin(); it != indices.rend(); ++it) {
        if (canvas.LayerCount() <= 1) {
            break;
        }
        const size_t idx = *it;
        if (idx >= canvas.LayerCount()) {
            continue;
        }
        LayerPtr layer = canvas.GetLayer(idx)->Clone();
        if (canvas.RemoveLayer(idx) == Status::Success) {
            if (history) {
                history->RecordRemoveLayer(idx, layer);
            }
            removed_any = true;
        }
    }

    if (removed_any) {
        Layer* active = canvas.ActiveLayer();
        panel.SelectionState().PruneMissing(canvas, active ? active->Id() : 0);
        panel.RefreshList();
        emit panel.layerChanged();
    }
}

} // namespace Draw
