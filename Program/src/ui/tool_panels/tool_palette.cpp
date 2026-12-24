#include "tool_palette.hpp"
#include "../../core/liquify/liquify_brush.hpp"

namespace Draw {

namespace {

constexpr double kDefaultSelectionBrushSizePx = 20;

// Caneta e borracha de seleção: do pincel só usam o tamanho (o traço é de borda dura, sem pressão).
// O modo binário só serve para o painel não oferecer mistura de cor.
BrushParams SelectionBrushParams(const char* name) {
    BrushParams params;
    params.name = name;
    params.mode = BrushPaintMode::BinaryPen;
    params.size = kDefaultSelectionBrushSizePx;
    return params;
}

// Liquify (F22): do pincel só o tamanho; o resto das opções fica na seção própria do painel.
BrushParams LiquifyBrushParams() {
    BrushParams params = SelectionBrushParams("Liquify");
    params.size = kLiquifyDefaultSizePx;
    return params;
}

} // namespace

ToolPalette::ToolPalette() {
    // Configura conjunto de ferramentas padrão do SAI e AzPainter
    tools_ = {
        { ToolId::Pen,         "Caneta",        BrushParams{"Caneta", BrushPaintMode::Color, 8.0, 0.0, 1.0, 1.0, 0.95, 0.0, 0.0, 0.8, 0.04} },
        { ToolId::Airbrush,    "Aerógrafo",     BrushParams{"Aerógrafo", BrushPaintMode::Color, 40.0, 0.2, 0.4, 0.0, 0.1, 0.0, 0.0, 0.0, 0.10} },
        { ToolId::Brush,       "Pincel",        BrushParams{"Pincel", BrushPaintMode::Brush, 20.0, 0.1, 1.0, 0.0, 0.7, 0.6, 0.3, 0.7, 0.08} },
        { ToolId::Water,       "Pincel d'Água", BrushParams{"Água", BrushPaintMode::WaterColor, 25.0, 0.0, 0.6, 0.0, 0.4, 0.85, 0.7, 0.5, 0.08} },
        { ToolId::Marker,      "Marcador",      BrushParams{"Marcador", BrushPaintMode::Marker, 16.0, 0.5, 0.8, 0.5, 0.95, 0.2, 0.0, 0.9, 0.05} },
        { ToolId::Eraser,      "Borracha",      BrushParams{"Borracha", BrushPaintMode::Eraser, 20.0, 0.0, 1.0, 0.0, 0.8, 0.0, 0.0, 0.0, 0.08} },
        { ToolId::Blur,        "Desfoque",      BrushParams{"Desfoque", BrushPaintMode::Blur, 30.0, 0.2, 0.8, 0.0, 0.3, 0.9, 0.0, 0.0, 0.08} },
        { ToolId::Smudge,      "Borrão (Dedo)", BrushParams{"Borrão", BrushPaintMode::Smudge, 25.0, 0.2, 0.9, 0.0, 0.4, 0.7, 0.0, 0.9, 0.08} },
        { ToolId::BinaryPen,   "Linha Binária", BrushParams{"Binário", BrushPaintMode::BinaryPen, 3.0, 1.0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.05} },
        { ToolId::Bucket,      "Balde",         BrushParams{} },
        { ToolId::Gradient,    "Gradiente",     BrushParams{} },
        { ToolId::Crop,        "Recorte",       BrushParams{} },
        { ToolId::Eyedropper,  "Conta-gotas",   BrushParams{} },
        { ToolId::SelectRect,  "Seleção Ret.",  BrushParams{} },
        { ToolId::SelectLasso, "Laço",          BrushParams{} },
        { ToolId::SelectWand,  "Varinha",       BrushParams{} },
        { ToolId::Move,        "Mover Camada",  BrushParams{} },
        { ToolId::Hand,        "Mão (Pan)",     BrushParams{} },
        { ToolId::Zoom,        "Zoom",          BrushParams{} },
        { ToolId::Rotate,      "Rotacionar",    BrushParams{} },
        { ToolId::LineworkPen,      "Caneta (Linework)",  BrushParams{} },
        { ToolId::LineworkCurve,    "Curva (Linework)",   BrushParams{} },
        { ToolId::LineworkLine,     "Linha (Linework)",   BrushParams{} },
        { ToolId::LineworkEdit,     "Editar Nós",         BrushParams{} },
        { ToolId::LineworkPressure, "Pressão do Nó",      BrushParams{} },
        { ToolId::LineworkWeight,   "Espessura do Traço", BrushParams{} },
        { ToolId::LineworkColor,    "Cor do Traço",       BrushParams{} },
        { ToolId::LineworkEraser,   "Borracha (Linework)", BrushParams{} },
        { ToolId::Ruler,            "Régua / Perspectiva", BrushParams{} },
        { ToolId::SelectPen,    "Caneta de Seleção",   SelectionBrushParams("Caneta de Seleção") },
        { ToolId::SelectEraser, "Borracha de Seleção", SelectionBrushParams("Borracha de Seleção") },
        { ToolId::Liquify,      "Liquify",             LiquifyBrushParams() },
        { ToolId::Shape,        "Formas",              BrushParams{} }
    };

    for (const auto& item : tools_) {
        working_tool_params_[item.id] = item.default_params;
    }

    SelectTool(ToolId::Pen);
}

void ToolPalette::SelectTool(ToolId id) noexcept {
    active_tool_id_ = id;
    if (auto it = working_tool_params_.find(id); it != working_tool_params_.end()) {
        current_brush_params_ = it->second;
        return;
    }
    current_brush_params_ = DefaultToolParams(id);
}

void ToolPalette::SetToolParams(ToolId id, const BrushParams& params) {
    working_tool_params_[id] = params;
    if (active_tool_id_ == id) {
        current_brush_params_ = params;
    }
}

const BrushParams* ToolPalette::FindToolParams(ToolId id) const noexcept {
    if (auto it = working_tool_params_.find(id); it != working_tool_params_.end()) {
        return &it->second;
    }
    return nullptr;
}

const BrushParams& ToolPalette::DefaultToolParams(ToolId id) const noexcept {
    static const BrushParams kEmpty{};
    for (const auto& item : tools_) {
        if (item.id == id) {
            return item.default_params;
        }
    }
    return kEmpty;
}

void ToolPalette::SetPresetParams(const std::string& preset_id, const BrushParams& params) {
    if (preset_id.empty()) {
        return;
    }
    working_preset_params_[preset_id] = params;
}

const BrushParams* ToolPalette::FindPresetParams(const std::string& preset_id) const noexcept {
    if (preset_id.empty()) {
        return nullptr;
    }
    if (auto it = working_preset_params_.find(preset_id); it != working_preset_params_.end()) {
        return &it->second;
    }
    return nullptr;
}

} // namespace Draw
