// Memória do último item escolhido em cada categoria de ferramenta. Quando o atalho da categoria
// (B, P, E...) ou o botão da faixa pede a ferramenta padrão, o painel volta ao último item usado:
// o último pincel (inclusive preset) em vez da ferramenta genérica. Separado de
// tool_panel_widget.cpp para manter os dois arquivos dentro do teto de linhas.
#include "tool_panel_widget.hpp"
#include "../../brush/brush_manager.hpp"

namespace Draw {

void ToolPanelWidget::SelectTool(ToolId id) {
    if (TryRestoreCategorySelection(id)) {
        return;
    }
    SelectToolExact(id);
}

void ToolPanelWidget::SelectToolExact(ToolId id) {
    if (id != ToolId::Eraser) {
        last_drawing_tool_id_ = id;
        last_drawing_preset_idx_ = -1;
    }
    if (tool_strip_) {
        tool_strip_->SetActiveTool(id);
    }
    brush_palette_->SelectTool(id);
}

void ToolPanelWidget::RememberCategorySelection(ToolId id, int preset_idx, ToolCategory category) {
    const ToolCategory cat = (category == ToolCategory::All) ? GetToolCategory(id) : category;
    if (cat == ToolCategory::All) {
        return;
    }
    CategorySelection& slot = category_selection_[static_cast<std::size_t>(cat)];
    slot.tool = id;
    slot.preset_idx = preset_idx;
    slot.valid = true;
}

bool ToolPanelWidget::TryRestoreCategorySelection(ToolId id) {
    const ToolCategory cat = GetToolCategory(id);
    if (cat == ToolCategory::All || id != GetDefaultToolForCategory(cat)) {
        return false;
    }
    CategorySelection& slot = category_selection_[static_cast<std::size_t>(cat)];
    if (!slot.valid) {
        return false;
    }
    if (slot.preset_idx >= 0 && brush_palette_) {
        const auto* preset = BrushManager::Instance().GetPreset(static_cast<std::size_t>(slot.preset_idx));
        // Preset apagado ou mudou de tópico desde a última escolha: não serve mais para esta categoria.
        if (preset && preset->tool_category == cat) {
            brush_palette_->SelectPreset(slot.preset_idx);
            return true;
        }
        slot.preset_idx = -1;
    }
    if (slot.tool == id) {
        return false;   // já é o item padrão da categoria
    }
    SelectToolExact(slot.tool);
    return true;
}

} // namespace Draw
