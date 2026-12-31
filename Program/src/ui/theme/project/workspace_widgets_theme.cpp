#include "workspace_widgets_theme.hpp"
#include "../live_theme.hpp"
#include "../fields/tab_field.hpp"

namespace Draw::ThemeProject::WorkspaceWidgetsTheme {

QString SelectionLauncherStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& b = spec.metrics.button;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    const QString container_rule = QString(
        "SelectionLauncherWidget {\n"
        "    background-color: %1;\n"
        "    border: %2px solid %3;\n"
        "    border-radius: %4px;\n"
        "}\n"
    ).arg(c.surface.overlay_rgba,
          QString::number(sh.border_thin_px),
          c.border.hover,
          QString::number(sh.radius_md_px));

    const QString button_base = QString(
        "QPushButton {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    border-radius: %5px;\n"
        "    padding: %6px %7px;\n"
        "    font-size: %8px;\n"
        "}\n"
    ).arg(c.surface.control,
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.border.control,
          QString::number(sh.radius_xs_px),
          QString::number(b.launcher_pad_v_px),
          QString::number(b.launcher_pad_h_px),
          QString::number(ty.base_font_px));

    const QString button_states = QString(
        "QPushButton:hover {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    border-color: %3;\n"
        "}\n"
        "QPushButton:pressed {\n"
        "    background-color: %4;\n"
        "}"
    ).arg(c.brand.primary_action_hover,
          c.text.on_accent,
          c.brand.primary_action,
          c.brand.primary_action_pressed);

    return container_rule + button_base + button_states;
}

QString LauncherConfirmButtonStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    return QString("background-color: %1; color: %2; font-weight: bold;")
        .arg(c.semantic.confirm, c.text.on_accent);
}

QString LauncherSkewButtonStyle(bool is_skew, const ThemeSpec& spec) {
    if (!is_skew) {
        return QString();
    }
    const auto& c = spec.colors;
    return QString("background-color: %1; color: %2; font-weight: bold;")
        .arg(c.brand.primary_action, c.text.on_accent);
}

QString CanvasDropMenuStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& m = spec.metrics.menu;
    const auto& sh = spec.metrics.shape;

    const QString menu_box = QString(
        "QMenu {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    padding: %5px;\n"
        "    border-radius: %6px;\n"
        "    font-size: %7px;\n"
        "}\n"
    ).arg(c.surface.elevated,
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.border.hover,
          QString::number(m.drop_menu_pad_px),
          QString::number(sh.radius_md_px),
          QString::number(m.drop_menu_font_px));

    const QString menu_items = QString(
        "QMenu::item {\n"
        "    padding: %1px %2px;\n"
        "    border-radius: %3px;\n"
        "}\n"
        "QMenu::item:selected {\n"
        "    background-color: %4;\n"
        "    color: %5;\n"
        "}"
    ).arg(QString::number(m.drop_menu_item_pad_v_px),
          QString::number(m.drop_menu_item_pad_h_px),
          QString::number(sh.radius_sm_px),
          c.brand.primary_action,
          c.text.on_accent);

    return menu_box + menu_items;
}

QString ColorWheelHexInputStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    return QString(
        "QLineEdit {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    border-radius: %5px;\n"
        "    font-family: %6;\n"
        "    font-size: %7px;\n"
        "    font-weight: bold;\n"
        "}\n"
        "QLineEdit:focus {\n"
        "    border: %3px solid %8;\n"
        "    background: %9;\n"
        "}"
    ).arg(c.surface.panel,
          LiveTheme::TextOnSoftFill(spec),
          QString::number(sh.border_thin_px),
          c.border.standard,
          QString::number(sh.radius_sm_px),
          ty.mono_font_family,
          QString::number(ty.base_font_px),
          c.brand.primary,
          c.surface.deep);
}

QString ColorSlidersTabsStyle(const ThemeSpec& spec) {
    return ThemeFields::BuildCompactTabStyle(spec);
}

QString QuickBarStabilizerLabelStyle(const ThemeSpec& spec) {
    return QString("font-weight: 600; color: %1;").arg(spec.colors.text.muted);
}

} // namespace Draw::ThemeProject::WorkspaceWidgetsTheme
