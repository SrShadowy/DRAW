#include "dock_field.hpp"

namespace Draw::ThemeFields {

QString BuildDockStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& d = spec.metrics.dock;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    const QString dock_base = QString(
        "/* Dock Widgets */\n"
        "QDockWidget {\n"
        "    font-size: %1px;\n"
        "}\n"
    ).arg(QString::number(ty.base_font_px));

    const QString dock_title = QString(
        "QDockWidget::title {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    font-weight: 500;\n"
        "    padding: %3px %4px;\n"
        "    text-align: left;\n"
        "    border-bottom: %5px solid %6;\n"
        "}\n"
    ).arg(c.surface.panel,
          c.text.secondary,
          QString::number(d.title_pad_v_px),
          QString::number(d.title_pad_h_px),
          QString::number(sh.border_thin_px),
          c.border.subtle);

    const QString dock_body = QString(
        "QDockWidget > QWidget {\n"
        "    background: %1;\n"
        "}\n"
    ).arg(c.surface.dock_body);

    return dock_base + dock_title + dock_body;
}

} // namespace Draw::ThemeFields
