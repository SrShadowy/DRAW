#include "tooltip_field.hpp"

namespace Draw::ThemeFields {

QString BuildTooltipStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& tp = spec.metrics.tooltip;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    return QString(
        "/* Tooltips */\n"
        "QToolTip {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    padding: %5px %6px;\n"
        "    border-radius: %7px;\n"
        "    font-size: %8px;\n"
        "}\n"
    ).arg(c.surface.control,
          c.text.bright,
          QString::number(sh.border_thin_px),
          c.border.hover,
          QString::number(tp.pad_v_px),
          QString::number(tp.pad_h_px),
          QString::number(sh.radius_sm_px),
          QString::number(ty.small_font_px));
}

} // namespace Draw::ThemeFields
