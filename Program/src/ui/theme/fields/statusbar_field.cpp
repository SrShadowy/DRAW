#include "statusbar_field.hpp"

namespace Draw::ThemeFields {

QString BuildStatusBarStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sb = spec.metrics.statusbar;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    return QString(
        "/* Status Bar */\n"
        "QStatusBar {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    font-size: %3px;\n"
        "    border-top: %4px solid %5;\n"
        "}\n"
        "QStatusBar QLabel {\n"
        "    color: %2;\n"
        "    padding: %6px %7px;\n"
        "}\n"
    ).arg(c.surface.window,
          c.text.muted,
          QString::number(ty.base_font_px),
          QString::number(sh.border_thin_px),
          c.border.subtle,
          QString::number(sb.label_pad_v_px),
          QString::number(sb.label_pad_h_px));
}

} // namespace Draw::ThemeFields
