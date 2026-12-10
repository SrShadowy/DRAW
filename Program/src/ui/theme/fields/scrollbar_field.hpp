#pragma once

#include "../theme_spec.hpp"
#include <QString>

namespace Draw::ThemeFields {

/// Constrói as regras QSS das barras de rolagem verticais e horizontais.
[[nodiscard]] QString BuildScrollBarStyle(const ThemeSpec& spec);

/// Constrói regra vertical compacta para áreas de scroll internas (ex.: grade de pincéis).
[[nodiscard]] QString BuildCompactVerticalScrollBarStyle(const ThemeSpec& spec);

} // namespace Draw::ThemeFields
