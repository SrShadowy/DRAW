#pragma once

#include "brush_preset.hpp"
#include <string>
#include <vector>

namespace Draw {

class BrushManager {
public:
    BrushManager();
    ~BrushManager() = default;

    [[nodiscard]] static BrushManager& Instance();

    static void SetConfigDirectory(const std::string& dir_path);
    // Pasta dos presets (draw_brushes.json); as pontas importadas vivem em <pasta>/tips.
    [[nodiscard]] static std::string ConfigDirectory();

    [[nodiscard]] const std::vector<BrushPreset>& Presets() const noexcept { return presets_; }
    [[nodiscard]] size_t PresetCount() const noexcept { return presets_.size(); }
    [[nodiscard]] const BrushPreset* GetPreset(size_t index) const noexcept;
    [[nodiscard]] BrushPreset* GetPreset(size_t index) noexcept;

    size_t AddPreset(const BrushPreset& preset);
    // Acrescenta vários de uma vez (importar .abr) e grava o JSON uma vez só.
    void AddPresets(const std::vector<BrushPreset>& presets);
    size_t DuplicatePreset(size_t index);
    bool RemovePreset(size_t index);
    bool UpdatePreset(size_t index, const BrushPreset& preset);

    void SaveToDisk(const std::string& file_path = "") const;
    void LoadFromDisk(const std::string& file_path = "");

private:
    std::vector<BrushPreset> presets_;
    void InitDefaults();
    static std::string DefaultConfigPath();
};

} // namespace Draw
