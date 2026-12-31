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
    // O mesmo que PeekPreset, para uma ferramenta fixa: lê o que ela guarda sem mudar nada.
    [[nodiscard]] static BrushParams PeekTool(ToolId id, const ToolPalette& palette, const BrushStateStore* store);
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

    // Os parâmetros com que este pincel viria se fosse escolhido, sem escolher nem guardar nada (F40c).
    [[nodiscard]] static BrushParams PeekPreset(const BrushPreset& preset, const ToolPalette& palette,
                                                const BrushStateStore* store);

    static void Persist(
        ToolPalette& palette,
        const std::string& active_preset_id,
        const BrushParams& params,
        BrushStateStore* store,
        bool suppress_disk_write);
};

} // namespace Draw
