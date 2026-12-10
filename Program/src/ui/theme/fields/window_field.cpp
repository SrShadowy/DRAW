#include "window_field.hpp"

namespace Draw::ThemeFields {

QString BuildWindowStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;

    const QString main_window_rule = QString(
        "/* INK Theme - Soft Graphite */\n"
        "QMainWindow {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "}\n\n"
    ).arg(c.surface.window, c.text.primary);

    const QString widget_rule = QString(
        "QWidget {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    font-family: %3;\n"
        "    font-size: %4px;\n"
        "}\n"
    ).arg(c.surface.window,
          c.text.primary,
          ty.ui_font_family,
          QString::number(ty.base_font_px));

    return main_window_rule + widget_rule;
}

} // namespace Draw::ThemeFields
