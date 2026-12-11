#include "tool_panel_widget.hpp"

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

bool ToolPanelWidget::IsToolPanelRowVisible(BrushParamId pid) const {
    for (const auto& [row_pid, row] : tool_panel_rows_) {
        if (row_pid == pid && row) {
            return !row->isHidden();
        }
    }
    return false;
}

} // namespace Draw
