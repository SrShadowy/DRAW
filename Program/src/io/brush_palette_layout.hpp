#pragma once

#include "../brush/brush_preset.hpp"
#include <string>
#include <vector>

namespace Draw {

// Arrumação da paleta inteira, com os pincéis de fábrica (que não têm arquivo em brushes/): a ordem
// de todos, por id, e os de fábrica que o usuário excluiu. Sem o arquivo, vale a ordem do código
// seguida da ordem de brushes/, como antes.
inline constexpr char kPaletteLayoutFile[] = "palette_layout.json";

// Grava só se mudou. false = não conseguiu gravar.
[[nodiscard]] bool SavePaletteLayout(const std::string& config_dir, const std::vector<BrushPreset>& presets,
                                     const std::vector<std::string>& removed_builtins);

// Tira os de fábrica excluídos e põe o resto na ordem gravada. Pincel que o arquivo não conhece (de
// uma versão nova, ou posto na pasta à mão) fica logo depois do que vinha antes dele em `presets`.
void ApplyPaletteLayout(const std::string& config_dir, std::vector<BrushPreset>& presets);

} // namespace Draw
