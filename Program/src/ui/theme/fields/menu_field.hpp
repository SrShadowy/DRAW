#pragma once

#include "../theme_spec.hpp"
#include <QString>

namespace Draw::ThemeFields {

/// Constrói as regras QSS da barra de menu e menus popup globais.
[[nodiscard]] QString BuildMenuStyle(const ThemeSpec& spec);

/// Constrói um estilo QMenu compacto reutilizável para menus de contexto.
[[nodiscard]] QString BuildContextMenuStyle(const ThemeSpec& spec);

} // namespace Draw::ThemeFields
