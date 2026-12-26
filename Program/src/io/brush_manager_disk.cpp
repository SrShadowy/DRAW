// Disco do BrushManager. Fica em io/ porque usa o .drawbrush e a gravação atômica (io -> brush);
// brush/ não inclui io/.
#include "../brush/brush_manager.hpp"
#include "../brush/brush_default_presets.hpp"
#include "../brush/brush_preset_json.hpp"
#include "../core/base/logger.hpp"
#include "brush_store.hpp"

#include <algorithm>
#include <filesystem>
#include <utility>

namespace Draw {

namespace {

std::string EnsureConfigDirectory() {
    const std::string dir = BrushManager::ConfigDirectory();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

std::string EditedBuiltinDirectory(const std::string& config) {
    return (std::filesystem::path(config) / kEditedBuiltinStoreFolder).string();
}

// O embutido como sai de fábrica; nullptr = não existe embutido com este id.
const BrushPreset* FactoryPreset(const std::string& id) {
    static const std::vector<BrushPreset> factory = [] {
        std::vector<BrushPreset> presets;
        AppendDefaultBrushPresets(presets);
        return presets;
    }();
    const auto it = std::find_if(factory.begin(), factory.end(),
                                 [&id](const BrushPreset& preset) { return preset.id == id; });
    return it != factory.end() ? &*it : nullptr;
}

bool DiffersFromFactory(const BrushPreset& preset) {
    const BrushPreset* factory = preset.is_builtin ? FactoryPreset(preset.id) : nullptr;
    return factory != nullptr && !SameBrushContent(preset, *factory);
}

// Só os alterados vão para o disco: os intocados continuam vindo do código e recebem as melhorias
// das próximas versões. Pasta à parte: na dos customizados, uma versão antiga os leria como cópias.
void SaveEditedBuiltins(const std::string& config, const std::vector<BrushPreset>& presets) {
    std::vector<BrushPreset> edited;
    for (const BrushPreset& preset : presets) {
        if (DiffersFromFactory(preset)) {
            edited.push_back(preset);
            edited.back().is_builtin = false;   // o armazenamento pula os embutidos
        }
    }
    const std::string store = EditedBuiltinDirectory(config);
    if (edited.empty() && !HasBrushStore(store)) {
        return;
    }
    if (!SaveBrushStore(store, edited)) {
        LOG_WARN("BrushManager", "Falha ao salvar algum pincel de fábrica alterado em {}", store);
    }
}

void ApplyEditedBuiltins(const std::string& config, std::vector<BrushPreset>& presets) {
    std::vector<BrushPreset> edited;
    LoadBrushStore(EditedBuiltinDirectory(config), edited);
    for (BrushPreset& saved : edited) {
        const auto it = std::find_if(presets.begin(), presets.end(), [&saved](const BrushPreset& preset) {
            return preset.is_builtin && preset.id == saved.id;
        });
        if (it != presets.end()) {
            saved.is_builtin = true;
            *it = std::move(saved);
        }
    }
}

} // namespace

bool BrushManager::IsEditedBuiltin(size_t index) const {
    return index < presets_.size() && DiffersFromFactory(presets_[index]);
}

bool BrushManager::RestoreBuiltin(size_t index) {
    if (!IsEditedBuiltin(index)) {
        return false;
    }
    presets_[index] = *FactoryPreset(presets_[index].id);
    SaveToDisk();
    return true;
}

void BrushManager::SaveToDisk(const std::string& file_path) const {
    if (!file_path.empty()) {
        if (!SaveBrushPresetsJson(file_path, presets_)) {
            LOG_WARN("BrushManager", "Falha ao salvar presets de pincel em {}", file_path);
        }
        return;
    }
    const std::string config = EnsureConfigDirectory();
    SaveEditedBuiltins(config, presets_);
    const std::string store = BrushStoreDirectory(config);
    if (!SaveBrushStore(store, presets_)) {
        LOG_WARN("BrushManager", "Falha ao salvar algum pincel em {}", store);
    }
}

void BrushManager::LoadFromDisk(const std::string& file_path) {
    std::error_code ec;
    if (!file_path.empty()) {
        if (std::filesystem::exists(file_path, ec) && !LoadBrushPresetsJson(file_path, presets_)) {
            LOG_WARN("BrushManager", "Falha ao carregar presets de pincel de {}", file_path);
        }
        return;
    }
    const std::string config = EnsureConfigDirectory();
    ApplyEditedBuiltins(config, presets_);
    if (MigrateLegacyBrushJson(config) == BrushStoreMigration::Failed) {
        // O JSON antigo continua valendo até a migração dar certo.
        const std::string legacy = (std::filesystem::path(config) / kLegacyBrushJsonFile).string();
        if (!LoadBrushPresetsJson(legacy, presets_)) {
            LOG_WARN("BrushManager", "Falha ao carregar presets de pincel de {}", legacy);
        }
        return;
    }
    LoadBrushStore(BrushStoreDirectory(config), presets_);
}

} // namespace Draw
