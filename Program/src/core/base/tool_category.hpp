#pragma once

#include "tool_id.hpp"

#include <cstdint>
#include <string_view>

namespace Draw {

// Categorias de ferramentas no estilo Clip Studio Paint. Vivem no core porque o preset de pincel
// (brush/) também guarda a sub-ferramenta em que aparece; a UI usa os mesmos valores na faixa.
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
    Linework,  // depois de All: o valor é persistido no layout (active_category)
    Guide,     // F41c/F41d: régua e guias de perspectiva (sempre no fim, pelo mesmo motivo)
    Deform,    // F22: liquify (também no fim)
    Shape      // F54: formas (também no fim)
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
    case ToolId::SelectPen:
    case ToolId::SelectEraser:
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
    case ToolId::Ruler:
        return ToolCategory::Guide;
    case ToolId::Liquify:
        return ToolCategory::Deform;
    case ToolId::Shape:
        return ToolCategory::Shape;
    default:
        return ToolCategory::Brush;
    }
}

// Ferramentas de seleção que se usam como pincel: têm tamanho e o traço vira área selecionada.
inline constexpr bool IsSelectionBrushTool(ToolId id) noexcept {
    return id == ToolId::SelectPen || id == ToolId::SelectEraser;
}

// Ferramentas fixas que do pincel do painel só usam o TAMANHO (com o anel do cursor): a caneta e a
// borracha de seleção e o liquify.
inline constexpr bool UsesBrushSizeOnly(ToolId id) noexcept {
    return IsSelectionBrushTool(id) || id == ToolId::Liquify;
}

// Sub-ferramentas que hospedam presets de pincel (as demais só têm ferramentas fixas).
inline constexpr bool IsPresetToolCategory(ToolCategory cat) noexcept {
    return cat == ToolCategory::Pen || cat == ToolCategory::Pencil ||
           cat == ToolCategory::Brush || cat == ToolCategory::Airbrush ||
           cat == ToolCategory::Blend || cat == ToolCategory::Eraser;
}

// Ids estáveis gravados no META do `.drawbrush` (nunca traduzir nem renomear).
inline constexpr const char* ToolCategoryStorageId(ToolCategory cat) noexcept {
    switch (cat) {
    case ToolCategory::Navigation:
        return "navigation";
    case ToolCategory::Move:
        return "move";
    case ToolCategory::Selection:
        return "selection";
    case ToolCategory::Eyedropper:
        return "eyedropper";
    case ToolCategory::Pen:
        return "pen";
    case ToolCategory::Pencil:
        return "pencil";
    case ToolCategory::Brush:
        return "brush";
    case ToolCategory::Airbrush:
        return "airbrush";
    case ToolCategory::Blend:
        return "blend";
    case ToolCategory::Eraser:
        return "eraser";
    case ToolCategory::Fill:
        return "fill";
    case ToolCategory::All:
        return "all";
    case ToolCategory::Linework:
        return "linework";
    case ToolCategory::Guide:
        return "guide";
    case ToolCategory::Deform:
        return "deform";
    case ToolCategory::Shape:
        return "shape";
    }
    return "brush";
}

// Desconhecido ou ausente = Brush (o comportamento de antes da F40).
inline ToolCategory ParseToolCategoryStorageId(std::string_view id) noexcept {
    if (id == "navigation") return ToolCategory::Navigation;
    if (id == "move") return ToolCategory::Move;
    if (id == "selection") return ToolCategory::Selection;
    if (id == "eyedropper") return ToolCategory::Eyedropper;
    if (id == "pen") return ToolCategory::Pen;
    if (id == "pencil") return ToolCategory::Pencil;
    if (id == "airbrush") return ToolCategory::Airbrush;
    if (id == "blend") return ToolCategory::Blend;
    if (id == "eraser") return ToolCategory::Eraser;
    if (id == "fill") return ToolCategory::Fill;
    if (id == "all") return ToolCategory::All;
    if (id == "linework") return ToolCategory::Linework;
    if (id == "guide") return ToolCategory::Guide;
    if (id == "deform") return ToolCategory::Deform;
    if (id == "shape") return ToolCategory::Shape;
    return ToolCategory::Brush;
}

} // namespace Draw
