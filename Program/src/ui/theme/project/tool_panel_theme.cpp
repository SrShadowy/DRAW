#include "tool_panel_theme.hpp"
#include "../live_theme.hpp"
#include "../fields/button_field.hpp"
#include "../fields/menu_field.hpp"
#include "../fields/scrollbar_field.hpp"

namespace Draw::ThemeProject::ToolPanelTheme {

QString StripButtonStyle(bool is_active, const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;

    if (is_active) {
        return QString(
            "QToolButton {\n"
            "    background: %1;\n"
            "    border: %2px solid %3;\n"
            "    border-radius: %4px;\n"
            "}\n"
            "QToolButton:hover {\n"
            "    background: %5;\n"
            "}"
        ).arg(c.semantic.accent_info_bg,
              QString::number(sh.border_active_px),
              c.semantic.accent_info,
              QString::number(sh.radius_sm_px),
              c.semantic.accent_info_bg_hover);
    }

    return QString(
        "QToolButton {\n"
        "    background: transparent;\n"
        "    border: %1px solid transparent;\n"
        "    border-radius: %2px;\n"
        "}\n"
        "QToolButton:hover {\n"
        "    background: %3;\n"
        "    border: %1px solid %4;\n"
        "}"
    ).arg(QString::number(sh.border_active_px),
          QString::number(sh.radius_sm_px),
          c.surface.control,
          c.border.hover);
}

QString PaletteHeaderTitleStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("font-weight: bold; color: %1; font-size: %2px;")
        .arg(c.semantic.accent_info, QString::number(ty.small_font_px));
}

QString CreateBrushButtonStyle(const ThemeSpec& spec) {
    const auto& b = spec.metrics.button;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    const QString base = ThemeFields::BuildSuccessActionButtonStyle(
        spec, b.badge_pad_v_px, b.badge_pad_h_px, sh.radius_xs_px);

    const QString size_rule = QString(
        "QPushButton {\n"
        "    font-size: %1px;\n"
        "}\n"
    ).arg(QString::number(ty.micro_font_px));

    return base + size_rule;
}

QString BrushGridScrollStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;

    const QString scroll_area = QString(
        "QScrollArea {\n"
        "    border: %1px solid %2;\n"
        "    background: %3;\n"
        "    border-radius: %4px;\n"
        "}\n"
    ).arg(QString::number(sh.border_thin_px),
          c.border.subtle,
          c.surface.deep,
          QString::number(sh.radius_xs_px));

    return scroll_area + ThemeFields::BuildCompactVerticalScrollBarStyle(spec);
}

QString BrushGridContainerStyle(const ThemeSpec& spec) {
    return QString("background: %1;").arg(spec.colors.surface.deep);
}

QString ContextMenuStyle(const ThemeSpec& spec) {
    return ThemeFields::BuildContextMenuStyle(spec);
}

QString StabilizerLabelStyle(const ThemeSpec& spec) {
    return QString("font-weight: bold; color: %1;").arg(spec.colors.semantic.accent_info);
}

QString SizePresetButtonStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    return QString(
        "QPushButton {\n"
        "    background: %1;\n"
        "    border: %2px solid %3;\n"
        "    border-radius: %4px;\n"
        "    color: %5;\n"
        "    font-size: %6px;\n"
        "    padding: 0px;\n"
        "}\n"
        "QPushButton:hover {\n"
        "    background: %7;\n"
        "    color: %8;\n"
        "    border-color: %9;\n"
        "}"
    ).arg(c.surface.control,
          QString::number(sh.border_thin_px),
          c.border.control,
          QString::number(sh.radius_xs_px),
          c.text.secondary,
          QString::number(ty.preset_font_pt),
          c.surface.control_hover,
          LiveTheme::TextOnSoftFill(spec),
          c.semantic.accent_info);
}

QString MoveTitleStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("font-weight: bold; color: %1; font-size: %2px;")
        .arg(c.semantic.accent_info, QString::number(ty.small_font_px));
}

QString MoveDescriptionStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("color: %1; font-size: %2px; line-height: %3px;")
        .arg(c.text.muted,
             QString::number(ty.micro_font_px),
             QString::number(ty.subtitle_font_px));
}

QString NudgeHeadingStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    const auto& p = spec.metrics.panel;
    return QString("color: %1; font-size: %2px; font-weight: bold; margin-top: %3px;")
        .arg(c.text.secondary,
             QString::number(ty.micro_font_px),
             QString::number(p.panel_margin_px));
}

QString NudgeButtonStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;

    return QString(
        "QPushButton {\n"
        "    background: %1;\n"
        "    border: %2px solid %3;\n"
        "    border-radius: %4px;\n"
        "    color: %5;\n"
        "    font-weight: bold;\n"
        "}\n"
        "QPushButton:hover {\n"
        "    background: %6;\n"
        "    color: %7;\n"
        "    border-color: %8;\n"
        "}"
    ).arg(c.surface.control,
          QString::number(sh.border_thin_px),
          c.border.control,
          QString::number(sh.radius_sm_px),
          c.text.secondary,
          c.surface.control_hover,
          LiveTheme::TextOnSoftFill(spec),
          c.semantic.accent_info);
}

BrushCellColors CellPaintColors(bool is_selected,
                                bool is_hovered,
                                bool is_selection_tool,
                                const ThemeSpec& spec) {
    const auto& c = spec.colors;
    BrushCellColors out;

    if (is_selected) {
        out.background = ThemeColors::ToQColor(c.semantic.raster_active_bg);
        out.border = ThemeColors::ToQColor(c.semantic.accent_info);
    } else if (is_hovered) {
        out.background = ThemeColors::ToQColor(c.semantic.cell_hover_bg);
        out.border = ThemeColors::ToQColor(c.semantic.cell_hover_border);
    } else {
        out.background = ThemeColors::ToQColor(c.semantic.cell_idle_bg);
        out.border = ThemeColors::ToQColor(c.semantic.cell_idle_border);
    }

    if (is_selection_tool) {
        out.label_text = ThemeColors::ToQColor(c.semantic.accent_info);
    } else if (is_selected) {
        out.label_text = ThemeColors::ToQColor(LiveTheme::TextOnSoftFill(spec));
    } else {
        out.label_text = ThemeColors::ToQColor(c.text.secondary);
    }

    return out;
}

} // namespace Draw::ThemeProject::ToolPanelTheme
