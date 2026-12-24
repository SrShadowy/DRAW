#include "brush_manager.hpp"
#include "brush_default_presets.hpp"
#include "../core/base/ui_text_mark.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <utility>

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
    dup.name = dup.name + TranslateUiText("Draw::UiText", " (Cópia)");
    dup.is_builtin = false;
    dup.toolbar_shortcut.clear();   // F34f: o atalho fica só com o original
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

bool BrushManager::MovePreset(size_t from, size_t to, bool before) {
    if (from >= presets_.size() || to >= presets_.size() || from == to) {
        return false;
    }
    // Depois de remover `from`, o alvo à direita desce uma posição; o de baixo fica onde está.
    const size_t insert_at = before ? (from < to ? to - 1 : to)
                                    : (from < to ? to : to + 1);
    BrushPreset moved = std::move(presets_[from]);
    presets_.erase(presets_.begin() + static_cast<std::ptrdiff_t>(from));
    presets_.insert(presets_.begin() + static_cast<std::ptrdiff_t>(insert_at), std::move(moved));
    SaveToDisk();
    return true;
}

std::string BrushManager::ConfigDirectory() {
    return ResolveDefaultBrushConfigDir();
}

} // namespace Draw
