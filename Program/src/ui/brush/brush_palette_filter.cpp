// F40 — filtro da paleta por sub-ferramenta, nome e tag. Separado da grade para ser testável sem
// widgets e para brush_palette_widget.cpp continuar dentro do teto de linhas.
#include "brush_palette_filter.hpp"

namespace Draw {

QString BrushSearchFold(const QString& text) {
    const QString decomposed = text.normalized(QString::NormalizationForm_D).toCaseFolded();
    QString out;
    out.reserve(decomposed.size());
    for (const QChar ch : decomposed) {
        if (ch.category() != QChar::Mark_NonSpacing) {
            out.append(ch);
        }
    }
    return out;
}

bool PresetMatchesFilter(const BrushPreset& preset,
                         ToolCategory category,
                         const QString& query,
                         const QString& tag) {
    if (category != ToolCategory::All && preset.tool_category != category) {
        return false;
    }
    const QString wanted_tag = BrushSearchFold(tag).trimmed();
    if (!wanted_tag.isEmpty()) {
        bool has_tag = false;
        for (const std::string& preset_tag : preset.tags) {
            if (BrushSearchFold(QString::fromStdString(preset_tag)) == wanted_tag) {
                has_tag = true;
                break;
            }
        }
        if (!has_tag) {
            return false;
        }
    }
    const QString needle = BrushSearchFold(query).trimmed();
    if (needle.isEmpty()) {
        return true;
    }
    if (BrushSearchFold(QString::fromStdString(preset.name)).contains(needle)) {
        return true;
    }
    for (const std::string& preset_tag : preset.tags) {
        if (BrushSearchFold(QString::fromStdString(preset_tag)).contains(needle)) {
            return true;
        }
    }
    return false;
}

} // namespace Draw
