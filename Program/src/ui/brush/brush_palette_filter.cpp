// F40 — filtro da paleta por sub-ferramenta, nome e tag. Separado da grade para ser testável sem
// widgets e para brush_palette_widget.cpp continuar dentro do teto de linhas.
#include "brush_palette_filter.hpp"
#include "brush_display_name.hpp"
#include "../../brush/brush_manager.hpp"

#include <algorithm>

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

std::vector<QString> AllBrushTags() {
    std::vector<QString> tags;
    for (const BrushPreset& preset : BrushManager::Instance().Presets()) {
        for (const std::string& tag : preset.tags) {
            const QString text = QString::fromStdString(tag);
            if (std::find(tags.begin(), tags.end(), text) == tags.end()) {
                tags.push_back(text);
            }
        }
    }
    std::sort(tags.begin(), tags.end(), [](const QString& a, const QString& b) {
        return QString::compare(a, b, Qt::CaseInsensitive) < 0;
    });
    return tags;
}

BrushPresetFilter MakeBrushPresetFilter(ToolCategory category,
                                        const QString& query,
                                        const QString& tag) {
    BrushPresetFilter filter;
    filter.category = category;
    filter.needle = BrushSearchFold(query).trimmed();
    filter.wanted_tag = BrushSearchFold(tag).trimmed();
    return filter;
}

bool PresetMatchesFilter(const BrushPreset& preset,
                         ToolCategory category,
                         const QString& query,
                         const QString& tag) {
    return PresetMatchesFilter(preset, MakeBrushPresetFilter(category, query, tag));
}

bool PresetMatchesFilter(const BrushPreset& preset, const BrushPresetFilter& filter) {
    if (filter.category != ToolCategory::All && preset.tool_category != filter.category) {
        return false;
    }
    if (!filter.wanted_tag.isEmpty()) {
        bool has_tag = false;
        for (const std::string& preset_tag : preset.tags) {
            if (BrushSearchFold(QString::fromStdString(preset_tag)) == filter.wanted_tag) {
                has_tag = true;
                break;
            }
        }
        if (!has_tag) {
            return false;
        }
    }
    if (filter.needle.isEmpty()) {
        return true;
    }
    if (BrushSearchFold(BrushDisplayName(preset)).contains(filter.needle)) {
        return true;
    }
    for (const std::string& preset_tag : preset.tags) {
        if (BrushSearchFold(QString::fromStdString(preset_tag)).contains(filter.needle)) {
            return true;
        }
    }
    return false;
}

} // namespace Draw
