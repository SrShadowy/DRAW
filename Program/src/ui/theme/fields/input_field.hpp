#pragma once

#include "../theme_spec.hpp"
#include <QString>

namespace Draw::ThemeFields {

/// Constrói as regras QSS para QComboBox, QSpinBox, QDoubleSpinBox e QLineEdit.
[[nodiscard]] QString BuildInputStyle(const ThemeSpec& spec);
[[nodiscard]] QString BuildCheckBoxStyle(const ThemeSpec& spec);
[[nodiscard]] QString BuildRadioButtonStyle(const ThemeSpec& spec);

/// Constrói regras de QGroupBox reutilizáveis em modais do projeto.
[[nodiscard]] QString BuildGroupBoxStyle(const ThemeSpec& spec);

} // namespace Draw::ThemeFields
