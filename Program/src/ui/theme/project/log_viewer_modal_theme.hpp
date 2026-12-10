#pragma once

#include "../theme.hpp"
#include <QDialog>
#include <QString>

namespace Draw::ThemeProject::LogViewerModalTheme {

/// Constrói o estilo completo do visualizador de logs (console monoespaçada e filtros).
[[nodiscard]] QString BuildDialogStyle(const ThemeSpec& spec = Theme::Active());

/// Aplica o estilo do visualizador de logs ao QDialog.
void Apply(QDialog* dialog, const ThemeSpec& spec = Theme::Active());

/// Estilo do rodapé com o caminho do arquivo de log.
[[nodiscard]] QString PathLabelStyle(const ThemeSpec& spec = Theme::Active());

} // namespace Draw::ThemeProject::LogViewerModalTheme
