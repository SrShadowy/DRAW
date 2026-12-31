#include "new_canvas_modal_theme.hpp"
#include "../fields/button_field.hpp"

namespace Draw::ThemeProject::NewCanvasModalTheme {

QString ColorSwatchButtonStyle(const QColor& color, const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;

    return QString("background-color: %1; border: %2px solid %3;")
        .arg(color.name(),
             QString::number(sh.border_thin_px),
             c.border.swatch);
}

QString ConfirmButtonStyle(const ThemeSpec& spec) {
    constexpr int kPadVPx = 6;
    constexpr int kPadHPx = 18;
    return ThemeFields::BuildPrimaryActionButtonStyle(spec, kPadVPx, kPadHPx, spec.metrics.shape.radius_md_px);
}

} // namespace Draw::ThemeProject::NewCanvasModalTheme
