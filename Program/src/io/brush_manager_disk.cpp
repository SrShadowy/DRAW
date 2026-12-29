// Disco do BrushManager. Fica em io/ porque usa o .drawbrush e a gravação atômica (io -> brush);
// brush/ não inclui io/.
#include "../brush/brush_manager.hpp"
#include "../brush/brush_default_presets.hpp"
#include "../brush/brush_preset_json.hpp"
#include "../core/base/logger.hpp"
#include "brush_palette_layout.hpp"
#include "brush_store.hpp"
#include "texture_library.hpp"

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

const std::vector<BrushPreset>& FactoryPresets() {
    static const std::vector<BrushPreset> factory = [] {
        std::vector<BrushPreset> presets;
        AppendDefaultBrushPresets(presets);
        return presets;
    }();
    return factory;
}

// O embutido como sai de fábrica; nullptr = não existe embutido com este id.
const BrushPreset* FactoryPreset(const std::string& id) {
    const std::vector<BrushPreset>& factory = FactoryPresets();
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

// F40d: o pincel que cita uma textura da biblioteca passa a usar a mascara dela; se o id sumiu,
// fica a copia embutida no proprio .drawbrush.
void ApplyTextureLibrary(const std::string& config, std::vector<BrushPreset>& presets) {
    bool any = false;
    for (const BrushPreset& preset : presets) {
        if (!preset.texture_library_id.empty()) {
            any = true;
            break;
        }
    }
    if (!any) {
        return;
    }
    const std::vector<TextureAsset> textures =
        LoadTextureStore((std::filesystem::path(config) / kTextureStoreFolder).string());
    for (BrushPreset& preset : presets) {
        if (preset.texture_library_id.empty()) {
            continue;
        }
        const auto it = std::find_if(textures.begin(), textures.end(),
                                     [&preset](const TextureAsset& asset) {
                                         return asset.id == preset.texture_library_id;
                                     });
        if (it != textures.end() && it->HasMask()) {
            preset.params.texture = it->mask;
        }
    }
}

std::vector<const BrushPreset*> RemovedBuiltins(const std::vector<BrushPreset>& presets) {
    std::vector<const BrushPreset*> removed;
    for (const BrushPreset& factory : FactoryPresets()) {
        const bool present = std::any_of(presets.begin(), presets.end(), [&factory](const BrushPreset& preset) {
            return preset.is_builtin && preset.id == factory.id;
        });
        if (!present) {
            removed.push_back(&factory);
        }
    }
    return removed;
}

} // namespace

size_t BrushManager::RemovedBuiltinCount() const {
    return RemovedBuiltins(presets_).size();
}

void BrushManager::RestoreRemovedBuiltins() {
    const std::vector<const BrushPreset*> removed = RemovedBuiltins(presets_);
    if (removed.empty()) {
        return;
    }
    for (const BrushPreset* factory : removed) {
        presets_.push_back(*factory);   // no fim: os índices em uso na interface não mudam
    }
    SaveToDisk();
}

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
    std::vector<std::string> removed;
    for (const BrushPreset* factory : RemovedBuiltins(presets_)) {
        removed.push_back(factory->id);
    }
    if (!SavePaletteLayout(config, presets_, removed)) {
        LOG_WARN("BrushManager", "Falha ao salvar a arrumação da paleta em {}", config);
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
    } else {
        LoadBrushStore(BrushStoreDirectory(config), presets_);
    }
    ApplyTextureLibrary(config, presets_);
    ApplyPaletteLayout(config, presets_);
}

} // namespace Draw
