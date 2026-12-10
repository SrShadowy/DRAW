#include "scrollbar_field.hpp"

namespace Draw::ThemeFields {

QString BuildScrollBarStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sc = spec.metrics.scrollbar;

    const QString vertical_rule = QString(
        "/* Scrollbars */\n"
        "QScrollBar:vertical {\n"
        "    background: %1;\n"
        "    width: %2px;\n"
        "    margin: 0;\n"
        "}\n"
        "QScrollBar::handle:vertical {\n"
        "    background: %3;\n"
        "    min-height: %4px;\n"
        "    border-radius: %5px;\n"
        "}\n"
        "QScrollBar::handle:vertical:hover {\n"
        "    background: %6;\n"
        "}\n"
        "QScrollBar::add-line:vertical,\n"
        "QScrollBar::sub-line:vertical {\n"
        "    height: 0;\n"
        "}\n"
    ).arg(c.surface.window,
          QString::number(sc.thickness_px),
          c.semantic.scrollbar_handle,
          QString::number(sc.handle_min_len_px),
          QString::number(sc.handle_radius_px),
          c.semantic.scrollbar_handle_hover);

    const QString horizontal_rule = QString(
        "QScrollBar:horizontal {\n"
        "    background: %1;\n"
        "    height: %2px;\n"
        "    margin: 0;\n"
        "}\n"
        "QScrollBar::handle:horizontal {\n"
        "    background: %3;\n"
        "    min-width: %4px;\n"
        "    border-radius: %5px;\n"
        "}\n"
        "QScrollBar::handle:horizontal:hover {\n"
        "    background: %6;\n"
        "}\n"
        "QScrollBar::add-line:horizontal,\n"
        "QScrollBar::sub-line:horizontal {\n"
        "    width: 0;\n"
        "}\n"
    ).arg(c.surface.window,
          QString::number(sc.thickness_px),
          c.semantic.scrollbar_handle,
          QString::number(sc.handle_min_len_px),
          QString::number(sc.handle_radius_px),
          c.semantic.scrollbar_handle_hover);

    return vertical_rule + horizontal_rule;
}

QString BuildCompactVerticalScrollBarStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sc = spec.metrics.scrollbar;

    return QString(
        "QScrollBar:vertical {\n"
        "    width: %1px;\n"
        "    background: %2;\n"
        "    margin: 0px;\n"
        "}\n"
        "QScrollBar::handle:vertical {\n"
        "    background: %3;\n"
        "    border-radius: %4px;\n"
        "    min-height: %5px;\n"
        "}\n"
        "QScrollBar::handle:vertical:hover {\n"
        "    background: %6;\n"
        "}\n"
        "QScrollBar::add-line:vertical,\n"
        "QScrollBar::sub-line:vertical {\n"
        "    height: 0px;\n"
        "}\n"
    ).arg(QString::number(sc.thickness_px),
          c.surface.deep,
          c.semantic.scrollbar_handle,
          QString::number(sc.handle_radius_px),
          QString::number(sc.compact_handle_min_len_px),
          c.semantic.accent_info);
}

} // namespace Draw::ThemeFields
