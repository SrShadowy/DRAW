#include "brush_manager.hpp"
#include "brush_default_presets.hpp"
#include "brush_preset_json.hpp"
#include "../core/logger.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <mutex>

namespace Draw {

namespace {

std::mutex& ConfigDirMutex() {
    static std::mutex m;
    return m;
}

std::string& CustomConfigDir() {
    static std::string dir;
    return dir;
}

std::string ResolveDefaultBrushConfigDir() {
    {
        std::lock_guard<std::mutex> lock(ConfigDirMutex());
        if (!CustomConfigDir().empty()) {
            return CustomConfigDir();
        }
    }

#if defined(_WIN32)
    const char* local_app = std::getenv("LOCALAPPDATA");
    std::filesystem::path base = (local_app && *local_app)
        ? std::filesystem::path(local_app)
        : std::filesystem::temp_directory_path();
#else
    const char* xdg = std::getenv("XDG_DATA_HOME");
    std::filesystem::path base;
    if (xdg && *xdg) {
        base = std::filesystem::path(xdg);
    } else {
        const char* home = std::getenv("HOME");
        base = (home && *home)
            ? (std::filesystem::path(home) / ".local" / "share")
            : std::filesystem::temp_directory_path();
    }
#endif
    return (base / "DRAW").string();
}

} // namespace

BrushManager& BrushManager::Instance() {
    static BrushManager instance;
    return instance;
}

BrushManager::BrushManager() {
    InitDefaults();
    LoadFromDisk();
}

void BrushManager::SetConfigDirectory(const std::string& dir_path) {
    std::lock_guard<std::mutex> lock(ConfigDirMutex());
    CustomConfigDir() = dir_path;
}

void BrushManager::InitDefaults() {
    presets_.clear();
    AppendDefaultBrushPresets(presets_);
}

const BrushPreset* BrushManager::GetPreset(size_t index) const noexcept {
    if (index < presets_.size()) {
        return &presets_[index];
    }
    return nullptr;
}

BrushPreset* BrushManager::GetPreset(size_t index) noexcept {
    if (index < presets_.size()) {
        return &presets_[index];
    }
    return nullptr;
}

size_t BrushManager::AddPreset(const BrushPreset& preset) {
    presets_.push_back(preset);
    SaveToDisk();
    return presets_.size() - 1;
}

void BrushManager::AddPresets(const std::vector<BrushPreset>& presets) {
    if (presets.empty()) return;
    presets_.insert(presets_.end(), presets.begin(), presets.end());
    SaveToDisk();
}

size_t BrushManager::DuplicatePreset(size_t index) {
    if (index >= presets_.size()) {
        return presets_.size();
    }
    BrushPreset dup = presets_[index];
    dup.id = "user_brush_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    dup.name = dup.name + " (Cópia)";
    dup.is_builtin = false;
    presets_.insert(presets_.begin() + static_cast<std::ptrdiff_t>(index + 1), dup);
    SaveToDisk();
    return index + 1;
}

bool BrushManager::RemovePreset(size_t index) {
    if (index >= presets_.size()) {
        return false;
    }
    presets_.erase(presets_.begin() + static_cast<std::ptrdiff_t>(index));
    SaveToDisk();
    return true;
}

bool BrushManager::UpdatePreset(size_t index, const BrushPreset& preset) {
    if (index >= presets_.size()) {
        return false;
    }
    presets_[index] = preset;
    SaveToDisk();
    return true;
}

std::string BrushManager::ConfigDirectory() {
    return ResolveDefaultBrushConfigDir();
}

std::string BrushManager::DefaultConfigPath() {
    std::filesystem::path dir(ResolveDefaultBrushConfigDir());
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return (dir / "draw_brushes.json").string();
}

void BrushManager::SaveToDisk(const std::string& file_path) const {
    const std::string path = file_path.empty() ? DefaultConfigPath() : file_path;
    if (!SaveBrushPresetsJson(path, presets_)) {
        LOG_WARN("BrushManager", "Falha ao salvar presets de pincel em {}", path);
    }
}

void BrushManager::LoadFromDisk(const std::string& file_path) {
    const std::string path = file_path.empty() ? DefaultConfigPath() : file_path;
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return;
    }
    if (!LoadBrushPresetsJson(path, presets_)) {
        LOG_WARN("BrushManager", "Falha ao carregar presets de pincel de {}", path);
    }
}

} // namespace Draw
