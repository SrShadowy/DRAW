// LayerPanelWidget: os botões, a barra de propriedades e o arrastar de linhas. Cada um só repassa o
// pedido a quem muda o documento.
#include "layer_panel_widget.hpp"
#include "layer_action_handler.hpp"
#include "layer_batch_actions.hpp"
#include "layer_reorder_handler.hpp"
#include "layer_row_builder.hpp"

namespace Draw {

void LayerPanelWidget::OnMoveLayerUpClicked() {
    if (canvas_) {
        LayerReorderHandler::MoveUp(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::OnMoveLayerDownClicked() {
    if (canvas_) {
        LayerReorderHandler::MoveDown(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::OnGroupToggleClicked() {
    if (canvas_) {
        LayerReorderHandler::ToggleGroup(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::OnOpacityChanged(int value) {
    if (canvas_) {
        LayerBatchActions::ApplyOpacity(*this, *canvas_, history_, value);
    }
}

void LayerPanelWidget::OnBlendModeChanged(int idx) {
    if (canvas_) {
        LayerBatchActions::ApplyBlendChoice(*this, *canvas_, history_, idx);
    }
}

void LayerPanelWidget::OnClippingToggled(bool c) {
    if (canvas_) {
        LayerBatchActions::ApplyClipping(*this, *canvas_, history_, c);
    }
}

void LayerPanelWidget::OnLockAlphaToggled(bool c) {
    if (canvas_) {
        LayerBatchActions::ApplyLockAlpha(*this, *canvas_, history_, c);
    }
}

void LayerPanelWidget::OnReferenceToggled(bool c) {
    if (canvas_) {
        LayerBatchActions::ApplyReference(*this, *canvas_, history_, c);
    }
}

void LayerPanelWidget::OnLayerColorToggled(bool c) {
    if (canvas_) {
        LayerBatchActions::ApplyLayerColorEnabled(*this, *canvas_, history_, c);
    }
}

void LayerPanelWidget::OnLayerColorChanged(Color32 main_col, Color32 sub_col) {
    if (canvas_) {
        LayerBatchActions::ApplyLayerColor(*this, *canvas_, history_, main_col, sub_col);
    }
}

void LayerPanelWidget::OnBorderToggled(bool checked) {
    if (!canvas_ || !canvas_->ActiveLayer()) {
        return;
    }
    BorderEffect border = canvas_->ActiveLayer()->Border();
    border.SetEnabled(checked);
    LayerBatchActions::ApplyBorder(*this, *canvas_, history_, border);
}

void LayerPanelWidget::OnBorderColorChanged(Color32 color) {
    if (!canvas_ || !canvas_->ActiveLayer()) {
        return;
    }
    BorderEffect border = canvas_->ActiveLayer()->Border();
    border.SetColor(color);
    border.SetEnabled(true);
    LayerBatchActions::ApplyBorder(*this, *canvas_, history_, border);
}

void LayerPanelWidget::OnBorderWidthChanged(int width_px) {
    if (!canvas_ || !canvas_->ActiveLayer()) {
        return;
    }
    BorderEffect border = canvas_->ActiveLayer()->Border();
    border.SetWidthPx(width_px);
    border.SetEnabled(true);
    LayerBatchActions::ApplyBorder(*this, *canvas_, history_, border);
}

void LayerPanelWidget::OnBorderHardnessChanged(int percent) {
    if (!canvas_ || !canvas_->ActiveLayer()) {
        return;
    }
    BorderEffect border = canvas_->ActiveLayer()->Border();
    border.SetHardness(percent / 100.0);
    border.SetEnabled(true);
    LayerBatchActions::ApplyBorder(*this, *canvas_, history_, border);
}

void LayerPanelWidget::OnNewLayerClicked() {
    if (coop_hooks_.in_session && coop_hooks_.in_session() && coop_hooks_.add_layer) {
        const Layer* active = canvas_ ? canvas_->ActiveLayer() : nullptr;
        coop_hooks_.add_layer(std::string(), active ? active->Id() : -1);
        return;
    }
    if (canvas_) {
        LayerActionHandler::NewLayer(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::OnAddFolderClicked() {
    if (canvas_) {
        LayerActionHandler::AddFolder(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::OnMergeDownClicked() {
    if (const QString refusal = canvas_ ? LayerActionHandler::MergeDownRefusal(*canvas_) : QString(); !refusal.isEmpty()) {
        emit actionRefused(refusal);
        return;
    }
    if (CoopRequestsMergeDown()) return;
    if (canvas_) {
        LayerActionHandler::MergeDown(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::OnMergeVisibleClicked() {
    if (canvas_) {
        LayerActionHandler::MergeShown(*this, *canvas_, history_, /*flatten=*/false);
    }
}

void LayerPanelWidget::OnFlattenClicked() {
    if (canvas_) {
        LayerActionHandler::MergeShown(*this, *canvas_, history_, /*flatten=*/true);
    }
}

void LayerPanelWidget::OnDeleteLayerClicked() {
    if (canvas_) {
        LayerActionHandler::DeleteLayer(*this, *canvas_, history_);
    }
}

void LayerPanelWidget::PromptRenameLayer(Layer* layer) {
    LayerRowBuilder::PromptRenameLayer(*this, layer);
}

void LayerPanelWidget::OnRowsReordered(int from_idx, const LayerDrop& drop) {
    if (canvas_) {
        LayerReorderHandler::Reorder(*this, *canvas_, history_, from_idx, drop);
    }
}

} // namespace Draw
