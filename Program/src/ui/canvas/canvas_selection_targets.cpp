// CanvasSelectionHandler — F39a: quais camadas um gesto de mover ou transformar alcança. Separado
// de canvas_selection_handler.cpp (teto G5).
#include "canvas_selection_handler.hpp"
#include "canvas_widget.hpp"
#include "../../core/layers/layer_tree.hpp"
#include "../../net/coop_plane.hpp"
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
        if (!widget.canvas_->FindLayerById(id)) {
            continue;
        }
        if (widget.coop_hooks_.allow_stroke && !widget.coop_hooks_.allow_stroke(id)) {
            return false;   // allow_stroke já avisou de quem é a camada
        }
    }
    return true;
}

Coop::MoveBase CanvasSelectionHandler::CoopGridsBefore(const CanvasWidget& widget, const std::vector<int>& targets) {
    Coop::MoveBase base;
    if (!widget.canvas_ || !widget.CoopInSession()) {
        return base;
    }
    base.stamp = widget.coop_hooks_.edit_stamp ? widget.coop_hooks_.edit_stamp() : 0;
    const auto add = [&base](const Layer* layer) {
        if (!layer) {
            return;
        }
        // Pasta só tem a máscara; os traços do Linework vão por CoopSubmitLineworkOfLastStep.
        if (!layer->IsLinework() && layer->Type() != LayerType::Folder) {
            base.planes.emplace_back(layer->Id(), layer->Grid().ShareTiles());
        }
        if (layer->HasMask()) {
            base.planes.emplace_back(Coop::MaskPlaneOf(layer->Id()), layer->MaskGrid().ShareTiles());
        }
    };
    if (targets.empty()) {
        add(widget.canvas_->ActiveLayer());
    }
    for (const int id : targets) {
        add(widget.canvas_->FindLayerById(id));
    }
    return base;
}

} // namespace Draw
