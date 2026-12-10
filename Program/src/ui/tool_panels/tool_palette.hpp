#pragma once

#include "../../brush/brush_params.hpp"
#include "../../core/tool_id.hpp"
#include <string>
#include <unordered_map>
#include <vector>

namespace Draw {

// Categorias de ferramentas no estilo Clip Studio Paint
enum class ToolCategory : uint8_t {
    Navigation = 0,
    Move,
    Selection,
    Eyedropper,
    Pen,
    Pencil,
    Brush,
    Airbrush,
    Blend,
    Eraser,
    Fill,
    All,
    Linework   // depois de All: o valor é persistido no layout (active_category)
};

inline ToolCategory GetToolCategory(ToolId id) {
    switch (id) {
    case ToolId::Zoom:
    case ToolId::Hand:
    case ToolId::Rotate:
        return ToolCategory::Navigation;
    case ToolId::Move:
        return ToolCategory::Move;
    case ToolId::SelectRect:
    case ToolId::SelectLasso:
    case ToolId::SelectWand:
        return ToolCategory::Selection;
    case ToolId::Eyedropper:
        return ToolCategory::Eyedropper;
    case ToolId::Pen:
    case ToolId::BinaryPen:
        return ToolCategory::Pen;
    case ToolId::Marker:
        return ToolCategory::Pencil;
    case ToolId::Brush:
    case ToolId::Water:
        return ToolCategory::Brush;
    case ToolId::Airbrush:
        return ToolCategory::Airbrush;
    case ToolId::Blur:
    case ToolId::Smudge:
        return ToolCategory::Blend;
    case ToolId::Eraser:
        return ToolCategory::Eraser;
    case ToolId::Bucket:
    case ToolId::Gradient:
    case ToolId::Crop:
        return ToolCategory::Fill;
    case ToolId::LineworkPen:
    case ToolId::LineworkEraser:
    case ToolId::LineworkWeight:
    case ToolId::LineworkColor:
    case ToolId::LineworkEdit:
    case ToolId::LineworkPressure:
    case ToolId::LineworkCurve:
    case ToolId::LineworkLine:
        return ToolCategory::Linework;
    default:
        return ToolCategory::Brush;
    }
}

inline bool IsSelectionTool(ToolId id) {
    return GetToolCategory(id) == ToolCategory::Selection;
}

inline bool IsLineworkTool(ToolId id) {
    return GetToolCategory(id) == ToolCategory::Linework;
}

// Ferramentas que não escrevem pixels e por isso valem também na camada Linework.
inline bool IsLayerNeutralTool(ToolId id) {
    const ToolCategory cat = GetToolCategory(id);
    return cat == ToolCategory::Navigation || cat == ToolCategory::Eyedropper;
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
    case ToolCategory::All:
    default:
        return ToolId::Pen;
    }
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
