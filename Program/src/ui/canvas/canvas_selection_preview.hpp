#pragma once

#include "../../core/base/tool_id.hpp"
#include "../../tools/selection_tool.hpp"
#include <QColor>
#include <QPainterPath>
#include <optional>

class QPainter;

namespace Draw {

// Prévia da seleção em andamento. Separado de canvas_overlay_renderer.cpp (teto G5).

// Contorno do retângulo ou do laço que está sendo arrastado; nullopt quando não há o que mostrar.
[[nodiscard]] std::optional<QPainterPath> BuildSelectionPreviewPath(const SelectionTool& tool, ToolId active_tool);

// Caneta e borracha de seleção: pinta a faixa do traço em andamento com `fill`. O contorno de
// verdade aparece ao soltar, quando o traço entra na seleção. false = nada a desenhar.
bool DrawSelectionBrushPreview(QPainter& painter, const SelectionTool& tool, ToolId active_tool,
                               const QColor& fill);

} // namespace Draw
