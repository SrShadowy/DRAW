#pragma once

#include "../theme_spec.hpp"
#include <QString>

namespace Draw::ThemeFields {

/// Constrói as regras QSS para dicas flutuantes (QToolTip).
[[nodiscard]] QString BuildTooltipStyle(const ThemeSpec& spec);

} // namespace Draw::ThemeFields
