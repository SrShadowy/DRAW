#include "brush_shortcuts.hpp"
#include "../shortcuts/shortcut_registry.hpp"
#include "../../brush/brush_manager.hpp"

#include <QString>
#include <algorithm>

namespace Draw {

namespace {

const std::string& KeyOf(const BrushPreset& preset) {
    return preset.id.empty() ? preset.name : preset.id;
}

} // namespace

QKeySequence BrushShortcutOf(const BrushPreset& preset) {
    return QKeySequence::fromString(QString::fromStdString(preset.toolbar_shortcut),
                                    QKeySequence::PortableText);
}

const BrushPreset* FindBrushByShortcut(const QKeySequence& sequence,
                                       const std::string& ignored_id) {
    if (sequence.isEmpty()) {
        return nullptr;
    }
    for (const BrushPreset& preset : BrushManager::Instance().Presets()) {
        if (preset.toolbar_shortcut.empty() || KeyOf(preset) == ignored_id) {
            continue;
        }
        if (BrushShortcutOf(preset) == sequence) {
            return &preset;
        }
    }
    return nullptr;
}

int DropTakenBrushShortcuts(std::vector<BrushPreset>& incoming, const ShortcutRegistry& registry) {
    std::vector<QKeySequence> accepted;
    int dropped = 0;
    for (BrushPreset& preset : incoming) {
        if (preset.toolbar_shortcut.empty()) {
            continue;
        }
        const QKeySequence sequence = BrushShortcutOf(preset);
        const bool repeated =
            std::find(accepted.begin(), accepted.end(), sequence) != accepted.end();
        if (sequence.isEmpty() || repeated || ShortcutRegistry::IsReserved(sequence) ||
            registry.Find(sequence) || FindBrushByShortcut(sequence)) {
            preset.toolbar_shortcut.clear();
            ++dropped;
            continue;
        }
        accepted.push_back(sequence);
    }
    return dropped;
}

} // namespace Draw
