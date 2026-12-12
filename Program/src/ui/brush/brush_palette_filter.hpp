#pragma once

#include <QString>
#include "../../brush/brush_preset.hpp"
#include "../../core/tool_category.hpp"

namespace Draw {

// F40: minúsculas e sem acentos, para "agua" achar "Água" e "pincel" achar "Píncel".
[[nodiscard]] QString BrushSearchFold(const QString& text);

// Um preset aparece na grade quando é da sub-ferramenta pedida (All = todas), tem a tag do filtro
// (vazia = qualquer) e o nome ou alguma tag contém a busca (vazia = qualquer).
[[nodiscard]] bool PresetMatchesFilter(const BrushPreset& preset,
                                       ToolCategory category,
                                       const QString& query,
                                       const QString& tag);

} // namespace Draw
