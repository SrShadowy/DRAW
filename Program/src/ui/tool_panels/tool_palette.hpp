#pragma once

#include "../../brush/brush_params.hpp"
#include "../../core/base/tool_category.hpp"
#include "../../core/base/tool_id.hpp"
#include <string>
#include <unordered_map>
#include <vector>

namespace Draw {

inline bool IsSelectionTool(ToolId id) {
    return GetToolCategory(id) == ToolCategory::Selection;
}

inline bool IsLineworkTool(ToolId id) {
    return GetToolCategory(id) == ToolCategory::Linework;
}

// Ferramentas que não pintam pixels e por isso valem também na camada Linework (Mover leva os nós).
inline bool IsLayerNeutralTool(ToolId id) {
    const ToolCategory cat = GetToolCategory(id);
    return cat == ToolCategory::Navigation || cat == ToolCategory::Eyedropper ||
           cat == ToolCategory::Guide || cat == ToolCategory::Move || cat == ToolCategory::Selection;
}

inline ToolId GetDefaultToolForCategory(ToolCategory cat) {
    switch (cat) {
    case ToolCategory::Navigation:
        return ToolId::Hand;
    case ToolCategory::Move:
        return ToolId::Move;
    case ToolCategory::Selection:
        return ToolId::SelectRect;
    case ToolCategory::Eyedropper:
        return ToolId::Eyedropper;
    case ToolCategory::Pen:
        return ToolId::Pen;
    case ToolCategory::Pencil:
        return ToolId::Marker;
    case ToolCategory::Brush:
        return ToolId::Brush;
    case ToolCategory::Airbrush:
        return ToolId::Airbrush;
    case ToolCategory::Blend:
        return ToolId::Smudge;
    case ToolCategory::Eraser:
        return ToolId::Eraser;
    case ToolCategory::Fill:
        return ToolId::Bucket;
    case ToolCategory::Linework:
        return ToolId::LineworkPen;
    case ToolCategory::Guide:
        return ToolId::Ruler;
    case ToolCategory::Deform:
        return ToolId::Liquify;
    case ToolCategory::Shape:
        return ToolId::Shape;
    case ToolCategory::All:
    default:
        return ToolId::Pen;
    }
}

// F40: sub-ferramentas que podem hospedar presets de pincel. As demais (navegação, seleção,
// mover, preencher, Linework) só têm ferramentas fixas.
inline bool IsPresetPlatformCategory(ToolCategory cat) {
    return IsPresetToolCategory(cat);
}

// Rótulo curto da categoria (faixa/paleta/editor). Estável na UI, não vai para o disco.
inline const char* ToolCategoryShortName(ToolCategory cat) {
    switch (cat) {
    case ToolCategory::Navigation:
        return "Navegação";
    case ToolCategory::Move:
        return "Mover";
    case ToolCategory::Selection:
        return "Seleção";
    case ToolCategory::Eyedropper:
        return "Gotas";
    case ToolCategory::Pen:
        return "Caneta";
    case ToolCategory::Pencil:
        return "Lápis";
    case ToolCategory::Brush:
        return "Pincel";
    case ToolCategory::Airbrush:
        return "Aerógrafo";
    case ToolCategory::Blend:
        return "Borrão";
    case ToolCategory::Eraser:
        return "Borracha";
    case ToolCategory::Fill:
        return "Preencher";
    case ToolCategory::Linework:
        return "Linework";
    case ToolCategory::Guide:
        return "Régua";
    case ToolCategory::Deform:
        return "Liquify";
    case ToolCategory::Shape:
        return "Formas";
    case ToolCategory::All:
        return "Todas";
    }
    return "Pincel";
}

struct ToolItem {
    ToolId id;
    std::string name;
    BrushParams default_params;
};

class ToolPalette {
public:
    ToolPalette();
    ~ToolPalette() = default;

    [[nodiscard]] ToolId ActiveToolId() const noexcept { return active_tool_id_; }
    void SelectTool(ToolId id) noexcept;

    [[nodiscard]] BrushParams& ActiveBrushParams() noexcept { return current_brush_params_; }
    [[nodiscard]] const BrushParams& ActiveBrushParams() const noexcept { return current_brush_params_; }

    void SetToolParams(ToolId id, const BrushParams& params);
    [[nodiscard]] const BrushParams* FindToolParams(ToolId id) const noexcept;
    [[nodiscard]] const BrushParams& DefaultToolParams(ToolId id) const noexcept;

    void SetPresetParams(const std::string& preset_id, const BrushParams& params);
    [[nodiscard]] const BrushParams* FindPresetParams(const std::string& preset_id) const noexcept;

    [[nodiscard]] const std::vector<ToolItem>& Tools() const noexcept { return tools_; }

private:
    std::vector<ToolItem> tools_;
    ToolId active_tool_id_ = ToolId::Pen;
    BrushParams current_brush_params_;
    std::unordered_map<ToolId, BrushParams> working_tool_params_;
    std::unordered_map<std::string, BrushParams> working_preset_params_;
};

} // namespace Draw
