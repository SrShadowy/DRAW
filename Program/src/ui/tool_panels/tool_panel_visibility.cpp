#include "tool_panel_widget.hpp"
#include "tool_panel_page.hpp"
#include "tool_panel_state_sync.hpp"
#include "../../brush/brush_manager.hpp"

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
    if (!UsesBrushSizeOnly(id)) {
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
    brush_palette_->SetPreviewAvailable(is_preset || (is_brush && !UsesBrushSizeOnly(id)));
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
    if (liquify_controls_.container) {
        liquify_controls_.container->setVisible(!is_preset && id == ToolId::Liquify);
    }
    if (shape_controls_.container) {
        shape_controls_.container->setVisible(!is_preset && id == ToolId::Shape);
    }
    if (gradient_editor_) {
        gradient_editor_->setVisible(!is_preset && id == ToolId::Gradient);
    }
    // Estabilizador e Mais são só do pincel. O Básico mostra o pincel ou as opções da ferramenta;
    // sem nenhum dos dois (mão, zoom, conta-gotas...), mostra o aviso.
    if (brush_basic_box_) {
        brush_basic_box_->setVisible(is_brush);
    }
    const QWidget* option_boxes[] = {move_controls_container_, selection_controls_container_,
                                     linework_controls_container_, bucket_controls_.container,
                                     guide_controls_.container, liquify_controls_.container,
                                     shape_controls_.container, gradient_editor_};
    bool has_tool_options = false;
    for (const QWidget* box : option_boxes) {
        has_tool_options = has_tool_options || (box && !box->isHidden());
    }
    for (ToolPanelPart part : {ToolPanelPart::Stabilizer, ToolPanelPart::More}) {
        if (ToolPanelPage* page = Page(part)) {
            page->SetActive(is_brush);
        }
    }
    if (ToolPanelPage* basic = Page(ToolPanelPart::Basic)) {
        basic->SetActive(is_brush || has_tool_options);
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

std::optional<BrushParams> ToolPanelWidget::StrokeParamsOf(const BrushCellWidget::Content& brush) const {
    if (brush.preset_idx >= 0) {
        const BrushPreset* preset = BrushManager::Instance().GetPreset(static_cast<size_t>(brush.preset_idx));
        return preset ? std::optional(ToolPanelStateSync::PeekPreset(*preset, palette_, state_store_)) : std::nullopt;
    }
    const bool paints = ToolPanelStateSync::IsBrushLikeTool(brush.tool_id) && !UsesBrushSizeOnly(brush.tool_id) &&
                        GetToolCategory(brush.tool_id) != ToolCategory::Shape;
    return paints ? std::optional(ToolPanelStateSync::PeekTool(brush.tool_id, palette_, state_store_)) : std::nullopt;
}

} // namespace Draw
