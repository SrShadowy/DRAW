#include "tool_strip_order.hpp"
#include "../../io/user_settings_favorites_io.hpp"
#include "../shortcuts/shortcut_registry.hpp"

#include <QMimeData>
#include <QStringList>
#include <utility>

namespace Draw {

namespace {

// Dica das ferramentas fixas com as teclas de fábrica, antes de StartMain ligar o registry.
const ShortcutRegistry& DefaultRegistry() {
    static const ShortcutRegistry registry;
    return registry;
}

bool ContainsCategory(const std::vector<ToolStripEntry>& entries, ToolCategory cat) {
    for (const ToolStripEntry& entry : entries) {
        if (!entry.is_favorite && entry.category == cat) {
            return true;
        }
    }
    return false;
}

bool ContainsFavorite(const std::vector<ToolStripEntry>& entries, const QString& preset_id) {
    for (const ToolStripEntry& entry : entries) {
        if (entry.is_favorite && entry.preset_id == preset_id) {
            return true;
        }
    }
    return false;
}

QString EntryKey(const ToolStripEntry& entry) {
    return entry.is_favorite
        ? QStringLiteral("1|") + entry.preset_id
        : QStringLiteral("0|") + QString::fromLatin1(ToolCategoryStorageId(entry.category));
}

// "T|chave": tipo (0 fixa, 1 atalho) + barra + chave.
constexpr int kEntryKeyPrefixChars = 2;

} // namespace

bool IsStripFixedCategory(ToolCategory cat) noexcept {
    for (const StripFixedTool& tool : kStripFixedTools) {
        if (tool.category == cat) {
            return true;
        }
    }
    return false;
}

QString FixedToolTooltip(const StripFixedTool& tool, const ShortcutRegistry* registry) {
    const ShortcutRegistry& active = registry ? *registry : DefaultRegistry();
    QString text = QString::fromUtf8(tool.tooltip);
    QStringList keys;
    for (const std::optional<ShortcutAction>& hint : tool.shortcut_hints) {
        if (!hint) {
            break;
        }
        for (const QKeySequence& sequence : active.ActiveSequences(*hint)) {
            keys.append(sequence.toString(QKeySequence::NativeText));
        }
    }
    if (!keys.isEmpty()) {
        text += QStringLiteral(" [%1]").arg(keys.join(QStringLiteral(" / ")));
    }
    return text;
}

std::vector<ToolStripEntry> DefaultToolStripEntries() {
    std::vector<ToolStripEntry> entries;
    entries.reserve(sizeof(kStripFixedTools) / sizeof(kStripFixedTools[0]));
    for (const StripFixedTool& tool : kStripFixedTools) {
        ToolStripEntry entry;
        entry.category = tool.category;
        entries.push_back(std::move(entry));
    }
    return entries;
}

std::vector<ToolStripEntry> NormalizeToolStripEntries(
    const std::vector<ToolStripEntry>& entries) {
    std::vector<ToolStripEntry> kept;
    kept.reserve(entries.size());
    std::size_t favorites = 0;
    for (const ToolStripEntry& entry : entries) {
        if (entry.is_favorite) {
            if (entry.preset_id.isEmpty() || favorites >= kMaxFavoritePresets ||
                ContainsFavorite(kept, entry.preset_id)) {
                continue;
            }
            kept.push_back(entry);
            ++favorites;
        } else {
            // Categoria desconhecida (arquivo não confiável) e repetida não entram.
            if (!IsStripFixedCategory(entry.category) || ContainsCategory(kept, entry.category)) {
                continue;
            }
            ToolStripEntry fixed;
            fixed.category = entry.category;
            kept.push_back(std::move(fixed));
        }
    }
    // Ferramentas que faltarem voltam no fim, na ordem de fábrica (a barra nunca perde uma fixa).
    for (const ToolStripEntry& fixed : DefaultToolStripEntries()) {
        if (!ContainsCategory(kept, fixed.category)) {
            kept.push_back(fixed);
        }
    }
    return kept;
}

std::vector<QString> FavoriteIdsFromEntries(const std::vector<ToolStripEntry>& entries) {
    std::vector<QString> ids;
    for (const ToolStripEntry& entry : entries) {
        if (entry.is_favorite) {
            ids.push_back(entry.preset_id);
        }
    }
    return ids;
}

std::vector<ToolStripEntry> EntriesWithFavorites(const std::vector<QString>& favorite_ids) {
    std::vector<ToolStripEntry> entries = DefaultToolStripEntries();
    entries.reserve(entries.size() + favorite_ids.size());
    for (const QString& preset_id : favorite_ids) {
        if (preset_id.isEmpty()) {
            continue;
        }
        ToolStripEntry entry;
        entry.is_favorite = true;
        entry.preset_id = preset_id;
        entries.push_back(std::move(entry));
    }
    return entries;
}

QMimeData* MakeToolStripEntryMime(const ToolStripEntry& entry) {
    auto* mime = new QMimeData();
    mime->setData(QString::fromLatin1(kToolStripEntryMime), EntryKey(entry).toUtf8());
    return mime;
}

std::optional<ToolStripEntry> ToolStripEntryFromMime(const QMimeData* mime) {
    if (!mime || !mime->hasFormat(QString::fromLatin1(kToolStripEntryMime))) {
        return std::nullopt;
    }
    const QString text = QString::fromUtf8(mime->data(QString::fromLatin1(kToolStripEntryMime)));
    if (text.size() <= kEntryKeyPrefixChars ||
        text.at(kEntryKeyPrefixChars - 1) != QLatin1Char('|')) {
        return std::nullopt;
    }
    if (text.at(0) == QLatin1Char('1')) {
        ToolStripEntry entry;
        entry.is_favorite = true;
        entry.preset_id = text.mid(kEntryKeyPrefixChars);
        if (entry.preset_id.isEmpty()) {
            return std::nullopt;
        }
        return entry;
    }
    if (text.at(0) != QLatin1Char('0')) {
        return std::nullopt;
    }
    const std::string key = text.mid(kEntryKeyPrefixChars).toStdString();
    const ToolCategory cat = ParseToolCategoryStorageId(key);
    if (std::string(ToolCategoryStorageId(cat)) != key || !IsStripFixedCategory(cat)) {
        return std::nullopt;
    }
    ToolStripEntry entry;
    entry.category = cat;
    return entry;
}

} // namespace Draw
