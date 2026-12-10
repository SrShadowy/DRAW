#include "layer_selection_state.hpp"
#include <algorithm>

namespace Draw {

void LayerSelectionState::Clear() noexcept {
    selected_ids_.clear();
    anchor_id_ = 0;
}

void LayerSelectionState::AddUnique(int layer_id) noexcept {
    if (layer_id <= 0) {
        return;
    }
    if (!IsSelected(layer_id)) {
        selected_ids_.push_back(layer_id);
    }
}

void LayerSelectionState::SelectSingle(int layer_id) noexcept {
    selected_ids_.clear();
    if (layer_id > 0) {
        selected_ids_.push_back(layer_id);
        anchor_id_ = layer_id;
    } else {
        anchor_id_ = 0;
    }
}

int LayerSelectionState::ToggleCtrl(int layer_id, int current_active_id) noexcept {
    if (layer_id <= 0) {
        return current_active_id;
    }

    auto it = std::find(selected_ids_.begin(), selected_ids_.end(), layer_id);
    if (it == selected_ids_.end()) {
        if (selected_ids_.empty() && current_active_id > 0 && current_active_id != layer_id) {
            selected_ids_.push_back(current_active_id);
        }
        selected_ids_.push_back(layer_id);
        anchor_id_ = layer_id;
        return layer_id;
    }

    // Sempre preserva ao menos uma camada selecionada.
    if (selected_ids_.size() <= 1) {
        anchor_id_ = layer_id;
        return layer_id;
    }

    selected_ids_.erase(it);
    if (anchor_id_ == layer_id) {
        anchor_id_ = selected_ids_.back();
    }

    if (current_active_id == layer_id || !IsSelected(current_active_id)) {
        return selected_ids_.back();
    }
    return current_active_id;
}

int LayerSelectionState::SelectRange(int target_id,
                                     const std::vector<int>& visible_ids_top_to_bottom,
                                     int fallback_anchor_id,
                                     bool additive) noexcept {
    if (target_id <= 0) {
        return fallback_anchor_id;
    }

    auto find_pos = [&](int id) -> ptrdiff_t {
        if (id <= 0) {
            return -1;
        }
        auto it = std::find(visible_ids_top_to_bottom.begin(), visible_ids_top_to_bottom.end(), id);
        if (it == visible_ids_top_to_bottom.end()) {
            return -1;
        }
        return std::distance(visible_ids_top_to_bottom.begin(), it);
    };

    const ptrdiff_t target_pos = find_pos(target_id);
    if (target_pos < 0) {
        if (additive) {
            AddUnique(target_id);
        } else {
            SelectSingle(target_id);
        }
        return target_id;
    }

    int effective_anchor = anchor_id_;
    ptrdiff_t anchor_pos = find_pos(effective_anchor);
    if (anchor_pos < 0) {
        effective_anchor = fallback_anchor_id;
        anchor_pos = find_pos(effective_anchor);
    }
    if (anchor_pos < 0) {
        effective_anchor = target_id;
        anchor_pos = target_pos;
    }

    anchor_id_ = effective_anchor;

    const ptrdiff_t lo = std::min(anchor_pos, target_pos);
    const ptrdiff_t hi = std::max(anchor_pos, target_pos);

    if (!additive) {
        selected_ids_.clear();
    }
    for (ptrdiff_t i = lo; i <= hi; ++i) {
        AddUnique(visible_ids_top_to_bottom[static_cast<size_t>(i)]);
    }

    return target_id;
}

int LayerSelectionState::ApplyClick(Canvas& canvas,
                                    size_t layer_idx,
                                    bool shift_held,
                                    bool ctrl_held,
                                    const std::vector<int>& visible_ids_top_to_bottom) noexcept {
    Layer* clicked = canvas.GetLayer(layer_idx);
    if (!clicked) {
        return -1;
    }

    const int clicked_id = clicked->Id();
    Layer* cur_active = canvas.ActiveLayer();
    const int cur_active_id = cur_active ? cur_active->Id() : 0;
    int target_active_id = clicked_id;

    if (shift_held) {
        target_active_id = SelectRange(clicked_id, visible_ids_top_to_bottom, cur_active_id, ctrl_held);
    } else if (ctrl_held) {
        target_active_id = ToggleCtrl(clicked_id, cur_active_id);
    } else {
        SelectSingle(clicked_id);
        target_active_id = clicked_id;
    }

    int target_idx = canvas.FindLayerIndexById(target_active_id);
    if (target_idx >= 0) {
        canvas.SetActiveLayerIndex(static_cast<size_t>(target_idx));
    }
    return target_idx;
}

void LayerSelectionState::PruneMissing(const Canvas& canvas, int active_layer_id) noexcept {
    selected_ids_.erase(
        std::remove_if(selected_ids_.begin(), selected_ids_.end(), [&](int id) {
            return id <= 0 || canvas.FindLayerById(id) == nullptr;
        }),
        selected_ids_.end()
    );

    if (anchor_id_ > 0 && canvas.FindLayerById(anchor_id_) == nullptr) {
        anchor_id_ = 0;
    }

    if (selected_ids_.empty() && active_layer_id > 0 && canvas.FindLayerById(active_layer_id) != nullptr) {
        selected_ids_.push_back(active_layer_id);
    }

    if (anchor_id_ == 0 && !selected_ids_.empty()) {
        anchor_id_ = (active_layer_id > 0 && IsSelected(active_layer_id))
            ? active_layer_id
            : selected_ids_.back();
    }
}

bool LayerSelectionState::IsSelected(int layer_id) const noexcept {
    if (layer_id <= 0) {
        return false;
    }
    return std::find(selected_ids_.begin(), selected_ids_.end(), layer_id) != selected_ids_.end();
}

std::vector<size_t> LayerSelectionState::SelectedIndicesAscending(const Canvas& canvas) const {
    std::vector<size_t> indices;
    indices.reserve(selected_ids_.size());
    for (int id : selected_ids_) {
        int idx = canvas.FindLayerIndexById(id);
        if (idx >= 0) {
            indices.push_back(static_cast<size_t>(idx));
        }
    }
    std::sort(indices.begin(), indices.end());
    indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
    return indices;
}

} // namespace Draw
