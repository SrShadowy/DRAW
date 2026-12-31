#pragma once

#include "../theme.hpp"
#include <QColor>
#include <QString>

namespace Draw::ThemeProject::NewCanvasModalTheme {

/// Constrói o estilo do botão de amostra de cor de papel em NewCanvasDialog.
[[nodiscard]] QString ColorSwatchButtonStyle(const QColor& color,
                                             const ThemeSpec& spec = Theme::Active());

/// O botão que cria (ou aplica) o canvas.
[[nodiscard]] QString ConfirmButtonStyle(const ThemeSpec& spec = Theme::Active());

} // namespace Draw::ThemeProject::NewCanvasModalTheme
