#pragma once

#include "../../brush/brush_tip.hpp"
#include <QString>

namespace Draw {

// Máscara -> PNG cinza (cinza = 255 − valor), o formato das pontas e texturas no disco.
// Cria as pastas que faltarem; false = não conseguiu gravar.
[[nodiscard]] bool WriteMaskPng(const BrushTip& tip, const QString& path);

} // namespace Draw
