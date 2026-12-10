#pragma once

#include "../theme_spec.hpp"
#include <QString>

namespace Draw::ThemeFields {

/// Constrói as regras QSS padrão para QSlider horizontal.
[[nodiscard]] QString BuildSliderStyle(const ThemeSpec& spec);

/// Constrói variante de slider para modais de filtros/ajustes com destaque em ação.
[[nodiscard]] QString BuildFilterSliderStyle(const ThemeSpec& spec);

} // namespace Draw::ThemeFields
