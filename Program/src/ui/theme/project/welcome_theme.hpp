#pragma once

#include "../theme.hpp"
#include <QString>

namespace Draw::ThemeProject::WelcomeTheme {

[[nodiscard]] QString DialogStyle(const ThemeSpec& spec = Theme::Active());

} // namespace Draw::ThemeProject::WelcomeTheme
