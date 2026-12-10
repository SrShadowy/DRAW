// LayerPanelWidget: ganchos do Draw Coop (F14/C2). Separado de layer_panel_widget.cpp (teto G5).

#include "layer_panel_widget.hpp"

namespace Draw {

void LayerPanelWidget::SetCoopHooks(CoopLayerHooks hooks) {
    coop_hooks_ = std::move(hooks);
    RefreshList();
}

bool LayerPanelWidget::CoopBlocks(const QString& what) {
    if (!coop_hooks_.in_session || !coop_hooks_.in_session()) {
        return false;
    }
    if (coop_hooks_.notify_blocked) {
        coop_hooks_.notify_blocked(what);
    }
    SyncActiveControls();   // devolve slider/combo ao valor real (sinais bloqueados no sync)
    return true;
}

bool LayerPanelWidget::CoopRequestsMergeDown() {
    if (!coop_hooks_.in_session || !coop_hooks_.in_session() || !coop_hooks_.merge_down) {
        return false;
    }
    if (canvas_ && canvas_->ActiveLayer()) {
        coop_hooks_.merge_down(canvas_->ActiveLayer()->Id());
    }
    return true;
}

bool LayerPanelWidget::CoopRequestsDuplicate(Layer* clicked) {
    if (!coop_hooks_.in_session || !coop_hooks_.in_session() || !coop_hooks_.duplicate) {
        return false;
    }
    // Mesmos alvos do Duplicar local: a selecao inteira se a clicada faz parte dela.
    std::vector<int> ids;
    if (canvas_ && clicked && selection_state_.Count() > 1 && selection_state_.IsSelected(clicked->Id())) {
        for (size_t idx : selection_state_.SelectedIndicesAscending(*canvas_)) {
            ids.push_back(canvas_->GetLayer(idx)->Id());
        }
    }
    if (ids.empty() && clicked) {
        ids.push_back(clicked->Id());
    }
    for (int id : ids) {
        coop_hooks_.duplicate(id);
    }
    return true;
}

} // namespace Draw
