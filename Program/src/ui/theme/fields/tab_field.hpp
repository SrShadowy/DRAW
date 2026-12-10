#pragma once

#include "../theme_spec.hpp"
#include <QString>

namespace Draw::ThemeFields {

/// Constrói as regras QSS para QTabBar e QTabWidget::pane.
[[nodiscard]] QString BuildTabStyle(const ThemeSpec& spec);

/// Constrói variante compacta de QTabBar::tab para painéis reduzidos (ex.: sliders de cor).
[[nodiscard]] QString BuildCompactTabStyle(const ThemeSpec& spec);

} // namespace Draw::ThemeFields
