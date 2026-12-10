#pragma once

#include "brush_tip.hpp"
#include <string_view>

namespace Draw {

// Pontas e texturas geradas por código. O "caminho" abaixo é gravado no preset como se fosse um
// arquivo, então duplicar e salvar um pincel embutido preserva a ponta e a textura.
inline constexpr std::string_view kBuiltinTipPrefix = "builtin:";
inline constexpr std::string_view kBristleTipPath = "builtin:bristle";
inline constexpr std::string_view kCanvasTexturePath = "builtin:canvas";

// nullptr quando o caminho não é um recurso embutido conhecido.
[[nodiscard]] BrushTipPtr BuiltinBrushTip(std::string_view path);

} // namespace Draw
