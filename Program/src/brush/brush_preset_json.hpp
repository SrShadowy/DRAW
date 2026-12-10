#pragma once

#include "brush_preset.hpp"
#include <string>
#include <vector>

namespace Draw {

// Serializa apenas os presets customizados (is_builtin == false) em JSON.
[[nodiscard]] bool SaveBrushPresetsJson(const std::string& file_path,
                                        const std::vector<BrushPreset>& presets);

// Carrega presets customizados de arquivo JSON e anexa em `out_presets`.
[[nodiscard]] bool LoadBrushPresetsJson(const std::string& file_path,
                                        std::vector<BrushPreset>& out_presets);

} // namespace Draw
