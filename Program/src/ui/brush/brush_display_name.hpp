#pragma once

#include "../../brush/brush_preset.hpp"
#include "../common/ui_text.hpp"

namespace Draw {

// Nome do pincel como a interface mostra: o de fábrica é traduzido; o do usuário, nunca. O nome
// gravado no preset (e enviado na sala) não muda.
[[nodiscard]] inline QString BrushDisplayName(const BrushPreset& preset) {
    return preset.is_builtin ? UiText::FromEngine(preset.name) : QString::fromStdString(preset.name);
}

} // namespace Draw
