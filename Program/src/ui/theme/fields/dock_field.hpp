#pragma once

#include "../theme_spec.hpp"
#include <QString>

namespace Draw::ThemeFields {

/// Constrói as regras QSS para QDockWidget e sua barra de título.
[[nodiscard]] QString BuildDockStyle(const ThemeSpec& spec);

} // namespace Draw::ThemeFields
