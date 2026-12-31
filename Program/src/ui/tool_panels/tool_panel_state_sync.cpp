#include "tool_panel_state_sync.hpp"
#include "../../io/brush_state_store.hpp"

namespace Draw {

bool ToolPanelStateSync::IsBrushLikeTool(ToolId id) noexcept {
    const ToolCategory cat = GetToolCategory(id);
    // As formas (F54) mostram os controles do pincel com que desenham.
    // A caneta e a borracha de seleção e o liquify também têm tamanho no painel, guardado como o
    // dos pincéis.
    return cat == ToolCategory::Pen || cat == ToolCategory::Pencil ||
           cat == ToolCategory::Brush || cat == ToolCategory::Airbrush ||
           cat == ToolCategory::Blend || cat == ToolCategory::Eraser ||
           cat == ToolCategory::Shape || UsesBrushSizeOnly(id);
}

std::string ToolPanelStateSync::ResolvePresetKeyId(const BrushPreset& preset) {
    return preset.id.empty() ? preset.name : preset.id;
}

void ToolPanelStateSync::HydrateTool(
    ToolId id,
    ToolPalette& palette,
    BrushStateStore* store,
    std::unordered_set<uint64_t>& loaded_keys) {
    if (!store || !store->IsOpen() || !IsBrushLikeTool(id)) {
        return;
    }
    const uint64_t key = BrushStateStore::ToolKey(static_cast<uint8_t>(id));
    if (!loaded_keys.insert(key).second) {
        return;
    }
    BrushStateRecord rec{};
    if (store->LoadLatest(key, rec)) {
        BrushParams restored = palette.DefaultToolParams(id);
        BrushStateStore::ApplyToBrushParams(rec, restored);
        palette.SetToolParams(id, restored);
    }
}

void ToolPanelStateSync::HydratePreset(
    const BrushPreset& preset,
    ToolPalette& palette,
    BrushStateStore* store,
    std::unordered_set<uint64_t>& loaded_keys) {
    const std::string key_id = ResolvePresetKeyId(preset);
    if (key_id.empty()) {
        return;
    }
    if (!palette.FindPresetParams(key_id)) {
        palette.SetPresetParams(key_id, preset.params);
    }
    if (!store || !store->IsOpen()) {
        return;
    }
    const uint64_t key = BrushStateStore::PresetKey(key_id);
    if (!loaded_keys.insert(key).second) {
        return;
    }
    BrushStateRecord rec{};
    if (store->LoadLatest(key, rec)) {
        BrushParams restored = preset.params;
        BrushStateStore::ApplyToBrushParams(rec, restored);
        palette.SetPresetParams(key_id, restored);
    }
}

BrushParams ToolPanelStateSync::PeekPreset(const BrushPreset& preset, const ToolPalette& palette,
                                           const BrushStateStore* store) {
    const std::string key_id = ResolvePresetKeyId(preset);
    if (const BrushParams* working = palette.FindPresetParams(key_id)) {
        return *working;
    }
    BrushParams params = preset.params;
    BrushStateRecord rec{};
    if (store && store->IsOpen() && store->LoadLatest(BrushStateStore::PresetKey(key_id), rec)) {
        BrushStateStore::ApplyToBrushParams(rec, params);
    }
    return params;
}

BrushParams ToolPanelStateSync::PeekTool(ToolId id, const ToolPalette& palette, const BrushStateStore* store) {
    if (const BrushParams* working = palette.FindToolParams(id)) {
        return *working;
    }
    BrushParams params = palette.DefaultToolParams(id);
    BrushStateRecord rec{};
    if (store && store->IsOpen() && store->LoadLatest(BrushStateStore::ToolKey(static_cast<uint8_t>(id)), rec)) {
        BrushStateStore::ApplyToBrushParams(rec, params);
    }
    return params;
}

void ToolPanelStateSync::Persist(
    ToolPalette& palette,
    const std::string& active_preset_id,
    const BrushParams& params,
    BrushStateStore* store,
    bool suppress_disk_write) {
    if (!active_preset_id.empty()) {
        palette.SetPresetParams(active_preset_id, params);
    } else {
        palette.SetToolParams(palette.ActiveToolId(), params);
    }
    if (suppress_disk_write || !store || !store->IsOpen()) {
        return;
    }
    if (active_preset_id.empty() && !IsBrushLikeTool(palette.ActiveToolId())) {
        return;
    }
    const uint64_t key = active_preset_id.empty()
                             ? BrushStateStore::ToolKey(static_cast<uint8_t>(palette.ActiveToolId()))
                             : BrushStateStore::PresetKey(active_preset_id);
    const BrushStateRecord rec = BrushStateStore::FromBrushParams(key, params);
    store->SaveState(key, rec);
}

} // namespace Draw
