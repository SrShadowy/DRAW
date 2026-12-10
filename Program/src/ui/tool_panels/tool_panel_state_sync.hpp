#pragma once

#include "tool_palette.hpp"
#include "../../brush/brush_preset.hpp"
#include <cstdint>
#include <string>
#include <unordered_set>

namespace Draw {

class BrushStateStore;

class ToolPanelStateSync {
public:
    [[nodiscard]] static bool IsBrushLikeTool(ToolId id) noexcept;
    [[nodiscard]] static std::string ResolvePresetKeyId(const BrushPreset& preset);

    static void HydrateTool(
        ToolId id,
        ToolPalette& palette,
        BrushStateStore* store,
        std::unordered_set<uint64_t>& loaded_keys);

    static void HydratePreset(
        const BrushPreset& preset,
        ToolPalette& palette,
        BrushStateStore* store,
        std::unordered_set<uint64_t>& loaded_keys);

    static void Persist(
        ToolPalette& palette,
        const std::string& active_preset_id,
        const BrushParams& params,
        BrushStateStore* store,
        bool suppress_disk_write);
};

} // namespace Draw
