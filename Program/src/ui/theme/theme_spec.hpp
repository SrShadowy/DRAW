#pragma once

#include "theme_colors.hpp"
#include "theme_metrics.hpp"
#include <vector>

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
// theme_presets_draw.cpp
[[nodiscard]] ThemeSpec DrawDark();
[[nodiscard]] ThemeSpec DrawLight();

struct Entry {
    const char* name;   // passa por UiText::tr
    ThemeSpec (*build)();
};
// Os prontos, na ordem em que aparecem para escolher.
[[nodiscard]] const std::vector<Entry>& All();

} // namespace ThemePresets

} // namespace Draw
