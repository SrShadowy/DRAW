// UserSettingsStore — cores recentes, paleta da imagem e biblioteca de paletas (F30, F40d).
#include "user_settings_store.hpp"
#include "../../core/base/logger.hpp"
#include "../../io/background_save.hpp"
#include <algorithm>
#include <utility>

namespace Draw {

void UserSettingsStore::AddRecentColor(Color32 color) {
    if (color.a == 0) {
        return;
    }
    auto& recent = settings_.palette.recent_colors;
    if (!recent.empty() && recent.front() == color) {
        return;
    }
    std::erase(recent, color);
    recent.insert(recent.begin(), color);
    UserSettingsPaletteIO::Sanitize(settings_.palette);
    bucket_save_timer_.start();   // mesmo debounce das demais opcoes de ferramenta
    emit paletteChanged();
}

void UserSettingsStore::ReplaceRecentColor(Color32 old_color, Color32 color) {
    auto& recent = settings_.palette.recent_colors;
    const auto it = std::find(recent.begin(), recent.end(), old_color);
    if (it == recent.end()) {
        AddRecentColor(color);
        return;
    }
    *it = color;
    bucket_save_timer_.start();
    emit paletteChanged();
}

void UserSettingsStore::RemoveRecentColor(Color32 color) {
    if (std::erase(settings_.palette.recent_colors, color) == 0) {
        return;
    }
    bucket_save_timer_.start();
    emit paletteChanged();
}

void UserSettingsStore::SetImagePalette(const std::vector<Color32>& palette) {
    PaletteData sane;
    sane.image_palette = palette;
    UserSettingsPaletteIO::Sanitize(sane);
    if (sane.image_palette == settings_.palette.image_palette) {
        return;
    }
    settings_.palette.image_palette = std::move(sane.image_palette);
    bucket_save_timer_.start();
    emit paletteChanged();
}

void UserSettingsStore::UpdatePaletteLibrary(const PaletteLibrary& library) {
    PaletteLibrary sane = library;
    SanitizePaletteLibrary(sane);
    if (sane == palette_library_) {
        return;
    }
    palette_library_ = std::move(sane);
    if (!palettes_path_.isEmpty()) {
        const std::string path = palettes_path_.toStdString();
        BackgroundSave::Shared().Post(path, [path, mine = palette_library_]() {
            if (!PaletteLibraryIO::Save(path, mine)) {
                LOG_WARN("App", "Não foi possível gravar as paletas: {}", path);
            }
        });
    }
    emit paletteChanged();
}

} // namespace Draw
