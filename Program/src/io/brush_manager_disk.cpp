// Disco do BrushManager. Fica em io/ porque usa o .drawbrush e a gravação atômica (io -> brush);
// brush/ não inclui io/.
#include "../brush/brush_manager.hpp"
#include "../brush/brush_preset_json.hpp"
#include "../core/base/logger.hpp"
#include "brush_store.hpp"

#include <filesystem>

namespace Draw {

namespace {

std::string EnsureConfigDirectory() {
    const std::string dir = BrushManager::ConfigDirectory();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

} // namespace

void BrushManager::SaveToDisk(const std::string& file_path) const {
    if (!file_path.empty()) {
        if (!SaveBrushPresetsJson(file_path, presets_)) {
            LOG_WARN("BrushManager", "Falha ao salvar presets de pincel em {}", file_path);
        }
        return;
    }
    const std::string store = BrushStoreDirectory(EnsureConfigDirectory());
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
