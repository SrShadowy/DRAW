// Troca de paleta raster <-> Linework conforme o tipo da camada ativa. Membros de ToolPanelWidget
// separados de tool_panel_widget.cpp para manter o arquivo dentro do teto de linhas.
#include "tool_panel_widget.hpp"

namespace Draw {

void ToolPanelWidget::SetLayerMode(LayerType type) {
    const bool vector = (type == LayerType::VectorLinework);
    const ToolId current = CurrentToolId();
    // Decide pela compatibilidade ferramenta × camada, não só pela troca de modo: uma ferramenta
    // vetorial restaurada da sessão anterior com camada raster ativa também precisa ser corrigida.
    const bool tool_fits = vector ? (IsLineworkTool(current) || IsLayerNeutralTool(current))
                                  : !IsLineworkTool(current);
    if (vector == vector_mode_ && tool_fits) {
        return;
    }
    vector_mode_ = vector;
    if (tool_strip_) {
        tool_strip_->SetVectorMode(vector);
    }
    if (tool_fits) {
        return;
    }

    if (vector) {
        raster_tool_before_vector_ = current;
        raster_preset_before_vector_ = active_preset_id_;
        SelectTool(last_linework_tool_);
        return;
    }
    RestoreSelection(raster_tool_before_vector_, raster_preset_before_vector_);
}

void ToolPanelWidget::ToggleLineworkEraser() {
    const ToolId current = CurrentToolId();
    if (current == ToolId::LineworkEraser) {
        // Restauração exata: a memória da categoria Linework guarda a própria borracha.
        SelectToolExact(linework_tool_before_eraser_);
        return;
    }
    linework_tool_before_eraser_ = IsLineworkTool(current) ? current : ToolId::LineworkPen;
    SelectToolExact(ToolId::LineworkEraser);
}

} // namespace Draw
