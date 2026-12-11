#pragma once

#include "brush_preset.hpp"
#include <string>
#include <vector>

namespace Draw {

// Serializa apenas os presets customizados (is_builtin == false) em JSON.
[[nodiscard]] std::string BrushPresetsJson(const std::vector<BrushPreset>& presets);

// Lê o JSON gerado por BrushPresetsJson e anexa em `out_presets` (false = JSON inválido).
[[nodiscard]] bool ParseBrushPresetsJson(const std::string& content,
                                         std::vector<BrushPreset>& out_presets);

// Grava o JSON em arquivo (truncando).
[[nodiscard]] bool SaveBrushPresetsJson(const std::string& file_path,
                                        const std::vector<BrushPreset>& presets);

// Carrega presets customizados de arquivo JSON e anexa em `out_presets`.
[[nodiscard]] bool LoadBrushPresetsJson(const std::string& file_path,
                                        std::vector<BrushPreset>& out_presets);

} // namespace Draw
