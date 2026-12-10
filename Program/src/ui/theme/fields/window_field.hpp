#pragma once

#include "../theme_spec.hpp"
#include <QString>

namespace Draw::ThemeFields {

/// Constrói as regras QSS base para QMainWindow e QWidget.
[[nodiscard]] QString BuildWindowStyle(const ThemeSpec& spec);

} // namespace Draw::ThemeFields
