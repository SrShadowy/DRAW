#pragma once

#include "../../brush/brush_params.hpp"
#include "../../core/base/tool_category.hpp"
#include "../../core/base/tool_id.hpp"
#include "../common/ui_text.hpp"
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

// Rótulo curto da categoria: também é o nome do traço no histórico e na sala, então fica em português
// no dado e só é traduzido ao mostrar (UiText::tr).
inline const char* ToolCategoryShortName(ToolCategory cat) {
    switch (cat) {
    case ToolCategory::Navigation:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Navegação");
    case ToolCategory::Move:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Mover");
    case ToolCategory::Selection:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Seleção");
    case ToolCategory::Eyedropper:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Gotas");
    case ToolCategory::Pen:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Caneta");
    case ToolCategory::Pencil:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Lápis");
    case ToolCategory::Brush:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Pincel");
    case ToolCategory::Airbrush:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Aerógrafo");
    case ToolCategory::Blend:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Borrão");
    case ToolCategory::Eraser:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Borracha");
    case ToolCategory::Fill:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Preencher");
    case ToolCategory::Linework:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Linework");
    case ToolCategory::Guide:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Régua");
    case ToolCategory::Deform:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Liquify");
    case ToolCategory::Shape:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Formas");
    case ToolCategory::All:
        return QT_TRANSLATE_NOOP("Draw::UiText", "Todas");
    }
    return QT_TRANSLATE_NOOP("Draw::UiText", "Pincel");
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
