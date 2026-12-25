#include "layer_reorder_handler.hpp"
#include "layer_panel_widget.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <algorithm>
#include <unordered_set>

namespace Draw {

namespace {

std::vector<int> CollectMovableSelectedIds(const LayerPanelWidget& panel, const Canvas& canvas) {
    const auto& sel = panel.SelectionState();
    std::unordered_set<int> sel_set(sel.SelectedIds().begin(), sel.SelectedIds().end());
    std::vector<int> ids;
    for (size_t idx : sel.SelectedIndicesAscending(canvas)) {
        const Layer* l = canvas.GetLayer(idx);
        if (!l) {
            continue;
        }
        // Se a pasta pai também está selecionada, Canvas::MoveLayer já move os filhos junto.
        if (l->ParentFolderId() != 0 && sel_set.count(l->ParentFolderId()) > 0) {
            continue;
        }
        ids.push_back(l->Id());
    }
    return ids;
}

std::vector<int> CollectMovableIdsWithFallback(LayerPanelWidget& panel, Canvas& canvas) {
    std::vector<int> ids = CollectMovableSelectedIds(panel, canvas);
    if (ids.empty()) {
        if (Layer* cur = canvas.ActiveLayer()) {
            ids.push_back(cur->Id());
        }
    }
    return ids;
}

void ToggleGroupMultiSelection(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history) {
    std::vector<int> raster_ids;
    bool all_grouped = true;
    for (size_t idx : panel.SelectionState().SelectedIndicesAscending(canvas)) {
        Layer* l = canvas.GetLayer(idx);
        if (!l || l->Type() == LayerType::Folder) {
            continue;
        }
        raster_ids.push_back(l->Id());
        if (l->ParentFolderId() == 0) {
            all_grouped = false;
        }
    }
    if (raster_ids.empty()) {
        return;
    }

    if (all_grouped) {
        for (int id : raster_ids) {
            if (Layer* l = canvas.FindLayerById(id)) {
                l->SetParentFolderId(0);
            }
        }
    } else {
        const int top_idx = canvas.FindLayerIndexById(raster_ids.back());
        const size_t insert_idx =
            (top_idx >= 0) ? static_cast<size_t>(top_idx + 1) : canvas.LayerCount();
        auto folder = std::make_shared<Layer>(
            TranslateUiText("Draw::UiText", "Grupo ") + std::to_string(canvas.LayerCount() + 1), LayerType::Folder);
        folder->SetId(canvas.NextLayerId());
        canvas.InsertLayer(insert_idx, folder);
        if (history) {
            history->RecordAddLayer(insert_idx, folder);
        }
        for (int id : raster_ids) {
            if (Layer* l = canvas.FindLayerById(id)) {
                l->SetParentFolderId(folder->Id());
            }
        }
    }
    panel.RefreshList();
    emit panel.layerChanged();
}

// O gesto inteiro é um passo do desfazer, com uma camada ou com várias.
void FinishMove(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, int layer_id,
                const LayerArrangement& before) {
    if (CaptureArrangement(canvas) == before) {
        return;
    }
    if (history) {
        history->RecordMoveLayer(canvas, layer_id, before);
    }
    panel.RefreshList();
    emit panel.layerChanged();
}

} // namespace

void LayerReorderHandler::MoveUp(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history) {
    const std::vector<int> ids = CollectMovableIdsWithFallback(panel, canvas);
    if (ids.empty()) {
        return;
    }
    const int top_idx = canvas.FindLayerIndexById(ids.back());
    if (top_idx < 0 || static_cast<size_t>(top_idx + 1) >= canvas.LayerCount()) {
        return;
    }
    const LayerArrangement before = CaptureArrangement(canvas);
    for (auto it = ids.rbegin(); it != ids.rend(); ++it) {
        StepLayer(canvas, *it, /*up=*/true);
    }
    FinishMove(panel, canvas, history, ids.back(), before);
}

void LayerReorderHandler::MoveDown(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history) {
    const std::vector<int> ids = CollectMovableIdsWithFallback(panel, canvas);
    if (ids.empty()) {
        return;
    }
    if (canvas.FindLayerIndexById(ids.front()) <= 0) {
        return;
    }
    const LayerArrangement before = CaptureArrangement(canvas);
    for (int id : ids) {
        StepLayer(canvas, id, /*up=*/false);
    }
    FinishMove(panel, canvas, history, ids.front(), before);
}

void LayerReorderHandler::ToggleGroup(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history) {
    if (panel.SelectionState().Count() > 1) {
        ToggleGroupMultiSelection(panel, canvas, history);
        return;
    }

    Layer* active = canvas.ActiveLayer();
    if (!active || active->Type() == LayerType::Folder) {
        return;
    }

    if (active->ParentFolderId() != 0) {
        active->SetParentFolderId(0);
    } else {
        size_t folder_idx = 0;
        bool found = false;
        for (size_t i = 0; i < canvas.LayerCount(); ++i) {
            if (canvas.GetLayer(i)->Type() == LayerType::Folder) {
                folder_idx = i;
                found = true;
                break;
            }
        }
        if (!found) {
            const size_t act_idx = canvas.ActiveLayerIndex();
            auto folder = std::make_shared<Layer>(
                TranslateUiText("Draw::UiText", "Grupo ") + std::to_string(canvas.LayerCount() + 1), LayerType::Folder);
            folder->SetId(canvas.NextLayerId());
            canvas.InsertLayer(act_idx + 1, folder);
            if (history) {
                history->RecordAddLayer(act_idx + 1, folder);
            }
            active->SetParentFolderId(folder->Id());
        } else {
            Reorder(
                panel,
                canvas,
                history,
                static_cast<int>(canvas.ActiveLayerIndex()),
                LayerDrop{static_cast<int>(folder_idx), true, canvas.GetLayer(folder_idx)->Id()});
            return;
        }
    }
    panel.RefreshList();
    emit panel.layerChanged();
}

void LayerReorderHandler::Reorder(
    LayerPanelWidget& panel,
    Canvas& canvas,
    HistoryManager* history,
    int from_idx,
    const LayerDrop& drop) {
    if (from_idx < 0 || static_cast<size_t>(from_idx) >= canvas.LayerCount()) {
        return;
    }
    const int moved_id = canvas.GetLayer(static_cast<size_t>(from_idx))->Id();
    const auto& sel = panel.SelectionState();
    const bool many = sel.Count() > 1 && sel.IsSelected(moved_id);
    const std::vector<int> ids = many ? CollectMovableSelectedIds(panel, canvas) : std::vector<int>{moved_id};

    const LayerArrangement before = CaptureArrangement(canvas);
    if (!MoveLayersTo(canvas, ids, drop)) {
        return;
    }
    if (Layer* folder = canvas.FindLayerById(drop.parent_id)) {
        folder->SetCollapsed(false);   // entrou numa pasta: mostra onde ficou
    }
    canvas.SetActiveLayerIndex(static_cast<size_t>(canvas.FindLayerIndexById(moved_id)));
    FinishMove(panel, canvas, history, moved_id, before);
}

} // namespace Draw
