#pragma once

#include "../theme.hpp"
#include <QString>

namespace Draw::ThemeProject::WorkspaceWidgetsTheme {

/// Estilo da cápsula flutuante de ações de seleção/transformação sobre o canvas.
[[nodiscard]] QString SelectionLauncherStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do botão de confirmação ("Aplicar") na barra flutuante de transformação.
[[nodiscard]] QString LauncherConfirmButtonStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do botão alternador de modo Inclinar (Skew) na barra de transformação.
[[nodiscard]] QString LauncherSkewButtonStyle(bool is_skew,
                                              const ThemeSpec& spec = Theme::Active());

/// Estilo do menu popup exibido ao soltar imagens no canvas.
[[nodiscard]] QString CanvasDropMenuStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo da caixa hexadecimal de cor em ColorWheelWidget.
[[nodiscard]] QString ColorWheelHexInputStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo compacto de abas para ColorSlidersWidget (RGB/HSV).
[[nodiscard]] QString ColorSlidersTabsStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do rótulo "Suavização:" na barra rápida superior (QuickBarWidget).
[[nodiscard]] QString QuickBarStabilizerLabelStyle(const ThemeSpec& spec = Theme::Active());

} // namespace Draw::ThemeProject::WorkspaceWidgetsTheme
