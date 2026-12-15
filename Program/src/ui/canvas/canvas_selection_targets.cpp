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
    // Numa sala do Draw Coop o gesto conjunto ainda não trafega: vale só a camada ativa.
    if (!widget.canvas_ || widget.CoopInSession()) {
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

} // namespace Draw
