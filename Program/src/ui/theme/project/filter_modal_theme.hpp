#pragma once

#include "../theme.hpp"
#include <QDialog>
#include <QString>

namespace Draw::ThemeProject::FilterModalTheme {

/// Constrói o estilo compartilhado pelos modais de filtros e efeitos
/// (Brilho/Contraste, Matiz/Saturação, Desfoque Gaussiano e futuros filtros).
[[nodiscard]] QString BuildDialogStyle(const ThemeSpec& spec = Theme::Active());

/// Aplica o estilo de modal de filtro a um QDialog.
void Apply(QDialog* dialog, const ThemeSpec& spec = Theme::Active());

} // namespace Draw::ThemeProject::FilterModalTheme
