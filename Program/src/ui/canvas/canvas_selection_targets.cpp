// CanvasSelectionHandler — F39a: quais camadas um gesto de mover ou transformar alcança. Separado
// de canvas_selection_handler.cpp (teto G5).
#include "canvas_selection_handler.hpp"
#include "canvas_widget.hpp"
#include "../../core/layers/layer_tree.hpp"
#include <utility>

namespace Draw {

void CanvasSelectionHandler::SetLayerSelectionProvider(CanvasWidget& widget,
                                                       std::function<std::vector<int>()> provider) {
    widget.selected_layer_ids_ = std::move(provider);
}

std::vector<int> CanvasSelectionHandler::GestureTargets(const CanvasWidget& widget) {
    if (!widget.canvas_) {
        return {};
    }
    const std::vector<int> selected = widget.selected_layer_ids_ ? widget.selected_layer_ids_() : std::vector<int>{};
    std::vector<int> targets = CollectGestureTargets(*widget.canvas_, selected);

    const Layer* active = widget.canvas_->ActiveLayer();
    const bool only_active = (targets.size() == 1) && active && (targets.front() == active->Id());
    if (only_active) {
        return {};   // o caminho de uma camada só, com as guardas de sempre
    }
    return targets;
}

bool CanvasSelectionHandler::CoopAllowsTargets(const CanvasWidget& widget, const std::vector<int>& targets) {
    if (!widget.canvas_ || !widget.CoopInSession()) {
        return true;
    }
    for (const int id : targets) {
        const Layer* layer = widget.canvas_->FindLayerById(id);
        if (!layer) {
            continue;
        }
        if (layer->HasMask()) {
            return !widget.CoopBlocksEdit("Mover camada com máscara");
        }
        if (widget.coop_hooks_.allow_stroke && !widget.coop_hooks_.allow_stroke(id)) {
            return false;   // allow_stroke já avisou de quem é a camada
        }
    }
    return true;
}

std::vector<std::pair<int, SparseGrid>> CanvasSelectionHandler::CoopGridsBefore(const CanvasWidget& widget,
                                                                              const std::vector<int>& targets) {
    std::vector<std::pair<int, SparseGrid>> grids;
    if (!widget.canvas_ || !widget.CoopInSession()) {
        return grids;
    }
    if (targets.empty()) {
        if (const Layer* active = widget.canvas_->ActiveLayer()) {
            grids.emplace_back(active->Id(), active->Grid());
        }
        return grids;
    }
    for (const int id : targets) {
        if (const Layer* layer = widget.canvas_->FindLayerById(id)) {
            grids.emplace_back(id, layer->Grid());
        }
    }
    return grids;
}

} // namespace Draw
