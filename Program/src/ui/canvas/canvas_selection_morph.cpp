// Expandir/Encolher a borda da seleção. Arquivo próprio porque canvas_selection_handler.cpp já
// está perto do teto (G5). O passo entra no histórico de seleção, como o inverter/desmarcar.

#include "canvas_selection_handler.hpp"
#include "canvas_widget.hpp"

namespace Draw {

void CanvasSelectionHandler::MorphSelection(CanvasWidget& widget, int32_t delta_px, bool round_corner) {
    if (!widget.canvas_) {
        return;
    }
    Selection& selection = widget.canvas_->GetSelection();
    if (!selection.HasSelection() || delta_px == 0) {
        return;
    }
    const Selection before = selection.SharedSnapshot();
    selection.Morph(delta_px, round_corner, widget.canvas_->Width(), widget.canvas_->Height());
    widget.RecordSelectionHistory(before, delta_px > 0 ? "Expandir Seleção" : "Encolher Seleção");
    UpdateLauncher(widget);
    widget.update();
}

} // namespace Draw
