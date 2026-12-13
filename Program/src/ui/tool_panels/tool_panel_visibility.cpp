#include "tool_panel_widget.hpp"
#include "tool_panel_state_sync.hpp"

#include <algorithm>

namespace Draw {

// F21c: a lista de controles escondidos vem do pincel ativo; o editor de pincel a edita. Vazio
// (o padrão dos pincéis de antes) = todos aparecem. Esconder não muda o traço (I8).
void ToolPanelWidget::ApplyToolPanelVisibility(const std::vector<BrushParamId>& hidden) {
    for (const auto& [pid, row] : tool_panel_rows_) {
        if (!row) {
            continue;
        }
        const bool hide = std::find(hidden.begin(), hidden.end(), pid) != hidden.end();
        row->setVisible(!hide);
    }
}

std::vector<BrushParamId> ToolPanelWidget::HiddenRowsOfFixedTool(ToolId id) const {
    std::vector<BrushParamId> hidden;
    if (!IsSelectionBrushTool(id)) {
        return hidden;
    }
    for (const auto& [pid, row] : tool_panel_rows_) {
        if (pid != BrushParamId::Size) {
            hidden.push_back(pid);
        }
    }
    return hidden;
}

// Qual seção de opções aparece para a ferramenta (ou preset) escolhida.
void ToolPanelWidget::UpdateContainerVisibility(ToolId id, bool is_preset) {
    const bool is_move = (!is_preset && GetToolCategory(id) == ToolCategory::Move);
    const bool is_brush = is_preset || ToolPanelStateSync::IsBrushLikeTool(id);
    if (brush_controls_container_) {
        brush_controls_container_->setVisible(is_brush);
    }
    if (move_controls_container_) {
        move_controls_container_->setVisible(is_move);
    }
    if (selection_controls_container_) {
        const bool is_selection = (!is_preset && IsSelectionTool(id));
        selection_controls_container_->setVisible(is_selection);
    }
    if (linework_controls_container_) {
        linework_controls_container_->setVisible(!is_preset && IsLineworkTool(id));
    }
    ShowBucketSectionFor(id, is_preset);
    if (guide_controls_.container) {
        guide_controls_.container->setVisible(!is_preset && id == ToolId::Ruler);
    }
}

bool ToolPanelWidget::IsToolPanelRowVisible(BrushParamId pid) const {
    for (const auto& [row_pid, row] : tool_panel_rows_) {
        if (row_pid == pid && row) {
            return !row->isHidden();
        }
    }
    return false;
}

} // namespace Draw
