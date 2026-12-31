#pragma once

#include <QString>
#include <vector>
#include "../../brush/brush_preset.hpp"
#include "../../core/base/tool_category.hpp"

namespace Draw {

// F40: minúsculas e sem acentos, para "agua" achar "Água" e "pincel" achar "Píncel".
[[nodiscard]] QString BrushSearchFold(const QString& text);

// As tags de todos os pincéis, em ordem alfabética.
[[nodiscard]] std::vector<QString> AllBrushTags();

// Um preset aparece na grade quando é da sub-ferramenta pedida (All = todas), tem a tag do filtro
// (vazia = qualquer) e o nome ou alguma tag contém a busca (vazia = qualquer).
[[nodiscard]] bool PresetMatchesFilter(const BrushPreset& preset,
                                       ToolCategory category,
                                       const QString& query,
                                       const QString& tag);

// Busca e tag já normalizadas uma vez: a grade testa todos os presets a cada tecla e não precisa
// refazer a normalização Unicode da busca para cada um.
struct BrushPresetFilter {
    ToolCategory category = ToolCategory::All;
    QString needle;       // BrushSearchFold(query).trimmed()
    QString wanted_tag;   // BrushSearchFold(tag).trimmed()
};

[[nodiscard]] BrushPresetFilter MakeBrushPresetFilter(ToolCategory category,
                                                      const QString& query,
                                                      const QString& tag);
[[nodiscard]] bool PresetMatchesFilter(const BrushPreset& preset, const BrushPresetFilter& filter);

} // namespace Draw
