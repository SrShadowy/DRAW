// Histórico da seleção: um passo próprio para selecionar/inverter/desmarcar. Fica num arquivo
// separado porque canvas_selection_handler.cpp e canvas_widget_commands.cpp já estão no teto (G5).

#include "canvas_widget.hpp"
#include "../../core/base/ui_text_mark.hpp"

namespace Draw {

void CanvasWidget::RecordSelectionHistory(const Selection& before, const std::string& description) {
    if (!canvas_) {
        return;
    }
    if (History().RecordSelection(before.SharedSnapshot(),
                                  canvas_->GetSelection().SharedSnapshot(), description)) {
        emit historyChanged();
    }
}

void CanvasWidget::SelectAll() {
    if (!canvas_) {
        return;
    }
    const Selection before = canvas_->GetSelection().SharedSnapshot();
    canvas_->GetSelection().SelectAll(canvas_->Width(), canvas_->Height());
    RecordSelectionHistory(before, DRAW_UI_TEXT("Draw::UiText", "Selecionar Tudo"));
    UpdateSelectionLauncher();
    update();
}

void CanvasWidget::Deselect() {
    if (!canvas_) {
        return;
    }
    const Selection before = canvas_->GetSelection().SharedSnapshot();
    canvas_->GetSelection().Clear();
    RecordSelectionHistory(before, DRAW_UI_TEXT("Draw::UiText", "Desmarcar"));
    UpdateSelectionLauncher();
    update();
}

} // namespace Draw
