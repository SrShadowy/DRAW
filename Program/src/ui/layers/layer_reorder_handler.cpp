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

int ComputeDropDestIndex(
    int from_idx,
    int to_idx,
    bool drop_below,
    size_t layer_count) {
    int dest_idx = to_idx;
    if (drop_below) {
        dest_idx = (from_idx < to_idx) ? (to_idx - 1) : to_idx;
    } else {
        dest_idx = (from_idx < to_idx) ? to_idx : (to_idx + 1);
    }
    return std::clamp(dest_idx, 0, static_cast<int>(layer_count - 1));
}

bool MoveVerticalStep(
    Canvas& canvas,
    HistoryManager* history,
    int id,
    int delta) {
    const int cur_idx = canvas.FindLayerIndexById(id);
    if (cur_idx < 0) {
        return false;
    }
    const int next_idx = cur_idx + delta;
    if (next_idx < 0 || static_cast<size_t>(next_idx) >= canvas.LayerCount()) {
        return false;
    }
    const size_t from = static_cast<size_t>(cur_idx);
    const size_t to = static_cast<size_t>(next_idx);
    if (canvas.MoveLayer(from, to) != Status::Success) {
        return false;
    }
    if (history) {
        history->RecordMoveLayer(id, from, to);
    }
    return true;
}

void MoveOneSelectedInReorder(
    Canvas& canvas,
    HistoryManager* history,
    int layer_id,
    int target_id,
    int dest_parent_id,
    bool drop_below) {
    Layer* m = canvas.FindLayerById(layer_id);
    Layer* t = canvas.FindLayerById(target_id);
    if (!m || !t) {
        return;
    }
    if (m->Type() == LayerType::Folder && t->ParentFolderId() == m->Id()) {
        return;
    }

    const int f_idx = canvas.FindLayerIndexById(layer_id);
    const int t_idx = canvas.FindLayerIndexById(target_id);
    if (f_idx < 0 || t_idx < 0 || f_idx == t_idx) {
        return;
    }

    m->SetParentFolderId(dest_parent_id);
    const int dest_idx = ComputeDropDestIndex(f_idx, t_idx, drop_below, canvas.LayerCount());
    if (f_idx != dest_idx) {
        canvas.MoveLayer(static_cast<size_t>(f_idx), static_cast<size_t>(dest_idx));
        if (history) {
            history->RecordMoveLayer(
                layer_id, static_cast<size_t>(f_idx), static_cast<size_t>(dest_idx));
        }
    }
}

void ReorderMultiSelection(
    LayerPanelWidget& panel,
    Canvas& canvas,
    HistoryManager* history,
    Layer* moved,
    Layer* target,
    bool drop_below) {
    if (panel.SelectionState().IsSelected(target->Id())) {
        return;
    }

    int dest_parent_id = target->ParentFolderId();
    if (target->Type() == LayerType::Folder && drop_below) {
        dest_parent_id = target->Id();
        target->SetCollapsed(false);
    }

    const std::vector<int> ids = CollectMovableSelectedIds(panel, canvas);
    const int target_id = target->Id();
    if (drop_below) {
        for (int id : ids) {
            MoveOneSelectedInReorder(canvas, history, id, target_id, dest_parent_id, drop_below);
        }
    } else {
        for (auto it = ids.rbegin(); it != ids.rend(); ++it) {
            MoveOneSelectedInReorder(canvas, history, *it, target_id, dest_parent_id, drop_below);
        }
    }

    const int active_idx = canvas.FindLayerIndexById(moved->Id());
    if (active_idx >= 0) {
        canvas.SetActiveLayerIndex(static_cast<size_t>(active_idx));
    }
    panel.RefreshList();
    emit panel.layerChanged();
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

    bool moved_any = false;
    for (auto it = ids.rbegin(); it != ids.rend(); ++it) {
        if (MoveVerticalStep(canvas, history, *it, 1)) {
            moved_any = true;
        }
    }
    if (moved_any) {
        panel.RefreshList();
        emit panel.layerChanged();
    }
}

void LayerReorderHandler::MoveDown(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history) {
    const std::vector<int> ids = CollectMovableIdsWithFallback(panel, canvas);
    if (ids.empty()) {
        return;
    }
    const int bot_idx = canvas.FindLayerIndexById(ids.front());
    if (bot_idx <= 0) {
        return;
    }

    bool moved_any = false;
    for (int id : ids) {
        if (MoveVerticalStep(canvas, history, id, -1)) {
            moved_any = true;
        }
    }
    if (moved_any) {
        panel.RefreshList();
        emit panel.layerChanged();
    }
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
                static_cast<int>(folder_idx),
                true);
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
    int to_idx,
    bool drop_below) {
    if (from_idx == to_idx) {
        return;
    }

    const size_t count = canvas.LayerCount();
    if (from_idx < 0 || static_cast<size_t>(from_idx) >= count ||
        to_idx < 0 || static_cast<size_t>(to_idx) >= count) {
        return;
    }

    Layer* moved = canvas.GetLayer(from_idx);
    Layer* target = canvas.GetLayer(to_idx);
    if (!moved || !target) {
        return;
    }

    const auto& sel = panel.SelectionState();
    if (sel.Count() > 1 && sel.IsSelected(moved->Id())) {
        ReorderMultiSelection(panel, canvas, history, moved, target, drop_below);
        return;
    }

    if (moved->Type() == LayerType::Folder && target->ParentFolderId() == moved->Id()) {
        return;
    }

    if (target->Type() == LayerType::Folder && drop_below) {
        moved->SetParentFolderId(target->Id());
        target->SetCollapsed(false);
    } else {
        moved->SetParentFolderId(target->ParentFolderId());
    }

    const int dest_idx = ComputeDropDestIndex(from_idx, to_idx, drop_below, count);
    if (from_idx != dest_idx) {
        const int layer_id = moved->Id();
        canvas.MoveLayer(from_idx, dest_idx);
        if (history) {
            history->RecordMoveLayer(layer_id, from_idx, dest_idx);
        }
    }
    canvas.SetActiveLayerIndex(dest_idx);
    panel.RefreshList();
    emit panel.layerChanged();
}

} // namespace Draw
