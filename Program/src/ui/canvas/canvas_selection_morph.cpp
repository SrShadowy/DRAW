// Expandir/Encolher a borda da seleção. Arquivo próprio porque canvas_selection_handler.cpp já
// está perto do teto (G5). O passo entra no histórico de seleção, como o inverter/desmarcar.

#include "canvas_selection_handler.hpp"
#include "canvas_widget.hpp"
#include "../../core/base/ui_text_mark.hpp"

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
    widget.RecordSelectionHistory(before, delta_px > 0 ? DRAW_UI_TEXT("Draw::UiText", "Expandir Seleção") : DRAW_UI_TEXT("Draw::UiText", "Encolher Seleção"));
    UpdateLauncher(widget);
    widget.update();
}

} // namespace Draw
