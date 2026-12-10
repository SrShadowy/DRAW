#pragma once

#include "../theme.hpp"
#include <QColor>
#include <QString>

namespace Draw::ThemeProject::ToolPanelTheme {

/// Cores resolvidas para pintura direta em BrushCellWidget::paintEvent.
struct BrushCellColors {
    QColor background;
    QColor border;
    QColor label_text;
};

/// Estilo dos botões de categoria da barra lateral de ferramentas (ToolStripWidget).
[[nodiscard]] QString StripButtonStyle(bool is_active, const ThemeSpec& spec = Theme::Active());

/// Estilo do título da paleta de pincéis.
[[nodiscard]] QString PaletteHeaderTitleStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do botão "+ Pincel" na paleta de pincéis.
[[nodiscard]] QString CreateBrushButtonStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo da QScrollArea da grade de pincéis.
[[nodiscard]] QString BrushGridScrollStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do container interno da grade de pincéis.
[[nodiscard]] QString BrushGridContainerStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do menu de contexto das células de pincel.
[[nodiscard]] QString ContextMenuStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do rótulo "Estabilizador:" no painel de ferramentas.
[[nodiscard]] QString StabilizerLabelStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo dos botões de tamanho predefinido de pincel.
[[nodiscard]] QString SizePresetButtonStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do título da seção de opções da ferramenta Mover.
[[nodiscard]] QString MoveTitleStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do texto descritivo da ferramenta Mover.
[[nodiscard]] QString MoveDescriptionStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do subtítulo de ajuste fino (Nudge) da ferramenta Mover.
[[nodiscard]] QString NudgeHeadingStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo dos botões direcionais de ajuste fino (Nudge 1px).
[[nodiscard]] QString NudgeButtonStyle(const ThemeSpec& spec = Theme::Active());

/// Resolve as cores de desenho de uma célula de pincel para o estado atual.
[[nodiscard]] BrushCellColors CellPaintColors(bool is_selected,
                                              bool is_hovered,
                                              bool is_selection_tool,
                                              const ThemeSpec& spec = Theme::Active());

} // namespace Draw::ThemeProject::ToolPanelTheme
