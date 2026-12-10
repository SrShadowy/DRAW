#pragma once

#include "brush_import.hpp"

namespace Draw {

// Lê um .abr (SPEC-005) e monta um preset por ponta amostrada (mapeamento do §8).
[[nodiscard]] BrushImportReport BuildAbrPresets(const QString& abr_path, const QString& tips_dir);

} // namespace Draw
