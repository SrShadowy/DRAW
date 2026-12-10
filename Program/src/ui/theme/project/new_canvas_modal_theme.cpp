#include "new_canvas_modal_theme.hpp"

namespace Draw::ThemeProject::NewCanvasModalTheme {

QString ColorSwatchButtonStyle(const QColor& color, const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;

    return QString("background-color: %1; border: %2px solid %3;")
        .arg(color.name(),
             QString::number(sh.border_thin_px),
             c.border.swatch);
}

} // namespace Draw::ThemeProject::NewCanvasModalTheme
