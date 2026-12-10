#include "tab_field.hpp"

namespace Draw::ThemeFields {

QString BuildTabStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& tb = spec.metrics.tab;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    const QString tab_normal = QString(
        "/* Tabs */\n"
        "QTabBar::tab {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    padding: %3px %4px;\n"
        "    border: %5px solid %6;\n"
        "    border-bottom: none;\n"
        "    border-top-left-radius: %7px;\n"
        "    border-top-right-radius: %7px;\n"
        "    margin-right: %8px;\n"
        "    font-size: %9px;\n"
        "}\n"
    ).arg(c.surface.panel,
          c.text.muted,
          QString::number(tb.pad_v_px),
          QString::number(tb.pad_h_px),
          QString::number(sh.border_thin_px),
          c.border.subtle,
          QString::number(sh.radius_md_px),
          QString::number(tb.margin_right_px),
          QString::number(ty.base_font_px));

    const QString tab_states = QString(
        "QTabBar::tab:selected {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    border-top: %3px solid %4;\n"
        "}\n"
        "QTabBar::tab:hover:!selected {\n"
        "    color: %5;\n"
        "    background: %6;\n"
        "}\n"
    ).arg(c.surface.elevated,
          c.text.bright,
          QString::number(tb.selected_top_border_px),
          c.brand.primary,
          c.text.primary,
          c.surface.control);

    const QString tab_pane = QString(
        "QTabWidget::pane {\n"
        "    border: %1px solid %2;\n"
        "    background: %3;\n"
        "}\n"
    ).arg(QString::number(sh.border_thin_px),
          c.border.subtle,
          c.surface.elevated);

    return tab_normal + tab_states + tab_pane;
}

QString BuildCompactTabStyle(const ThemeSpec& spec) {
    const auto& tb = spec.metrics.tab;
    const auto& ty = spec.metrics.typography;

    return QString(
        "QTabBar::tab {\n"
        "    font-size: %1px;\n"
        "    padding: %2px %3px;\n"
        "}\n"
    ).arg(QString::number(ty.base_font_px),
          QString::number(tb.compact_pad_v_px),
          QString::number(tb.compact_pad_h_px));
}

} // namespace Draw::ThemeFields
