#pragma once

#include "brush_preset.hpp"
#include <vector>

namespace Draw {

// Constrói os presets embutidos padrão de pincéis e borrachas.
void AppendDefaultBrushPresets(std::vector<BrushPreset>& out_presets);

} // namespace Draw
