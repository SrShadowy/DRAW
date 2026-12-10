#pragma once

#include "theme_colors.hpp"
#include "theme_metrics.hpp"

namespace Draw {

/// Especificação completa de um tema: paleta de cores + métricas de layout.
/// Projetada como tipo de valor mutável para edição via UI ou API externa.
struct ThemeSpec {
    ThemePalette colors;
    ThemeMetrics metrics;
};

namespace ThemePresets {

/// Retorna o tema padrão "INK - Soft Graphite" com todas as cores e métricas preenchidas.
[[nodiscard]] ThemeSpec SoftGraphite();

} // namespace ThemePresets

} // namespace Draw
