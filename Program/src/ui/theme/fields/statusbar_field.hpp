#pragma once

#include "../theme_spec.hpp"
#include <QString>

namespace Draw::ThemeFields {

/// Constrói as regras QSS para QStatusBar e seus rótulos.
[[nodiscard]] QString BuildStatusBarStyle(const ThemeSpec& spec);

} // namespace Draw::ThemeFields
