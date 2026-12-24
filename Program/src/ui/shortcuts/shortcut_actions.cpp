#include "shortcut_actions.hpp"
#include <algorithm>
#include <string_view>

namespace Draw {

namespace {

using A = ShortcutAction;
using C = ShortcutCategory;

// Padroes de fabrica = exatamente o que o app fazia antes da F12 (keymap_manager.cpp,
// menu_builder.cpp e startmain.ui). Acao sem tecla antes continua sem tecla.
// Ordem = ordem do enum (verificado em InfoOf e no teste test_shortcut_registry).
constexpr ShortcutActionInfo kActions[] = {
    {A::ToolPen, "tool.pen", "Caneta", C::Tools, {"P", nullptr, nullptr}},
    {A::ToolAirbrush, "tool.airbrush", "Aerógrafo", C::Tools, {}},
    {A::ToolBrush, "tool.brush", "Pincel", C::Tools, {"B", nullptr, nullptr}},
    {A::ToolWater, "tool.water", "Pincel d'Água", C::Tools, {}},
    {A::ToolMarker, "tool.marker", "Marcador", C::Tools, {}},
    {A::ToolEraser, "tool.eraser", "Borracha", C::Tools, {}},
    {A::ToolBlur, "tool.blur", "Desfoque", C::Tools, {}},
    {A::ToolSmudge, "tool.smudge", "Borrão (Dedo)", C::Tools, {}},
    {A::ToolBinaryPen, "tool.binary_pen", "Linha Binária", C::Tools, {}},
    {A::ToolBucket, "tool.bucket", "Balde", C::Tools, {"G", nullptr, nullptr}},
    {A::ToolGradient, "tool.gradient", "Gradiente", C::Tools, {}},
    {A::ToolCrop, "tool.crop", "Recorte", C::Tools, {}},
    {A::ToolEyedropper, "tool.eyedropper", "Conta-gotas", C::Tools, {"I", nullptr, nullptr}},
    {A::ToolSelectRect, "tool.select_rect", "Seleção Retangular", C::Tools, {"M", nullptr, nullptr}},
    {A::ToolSelectLasso, "tool.select_lasso", "Laço", C::Tools, {"S", "L", nullptr}},
    {A::ToolSelectWand, "tool.select_wand", "Varinha", C::Tools, {"W", nullptr, nullptr}},
    {A::ToolMove, "tool.move", "Mover Camada", C::Tools, {"V", nullptr, nullptr}},
    {A::ToolHand, "tool.hand", "Mão (Pan)", C::Tools, {}},
    {A::ToolZoom, "tool.zoom", "Zoom", C::Tools, {}},
    {A::ToolRotate, "tool.rotate", "Rotacionar", C::Tools, {}},
    {A::ToolLineworkPen, "tool.linework_pen", "Caneta (Linework)", C::Tools, {}},
    {A::ToolLineworkEraser, "tool.linework_eraser", "Borracha (Linework)", C::Tools, {}},
    {A::ToolLineworkWeight, "tool.linework_weight", "Espessura do Traço (Linework)", C::Tools, {}},
    {A::ToolLineworkColor, "tool.linework_color", "Cor do Traço (Linework)", C::Tools, {}},
    {A::ToolLineworkEdit, "tool.linework_edit", "Editar Nós (Linework)", C::Tools, {}},
    {A::ToolLineworkPressure, "tool.linework_pressure", "Pressão do Nó (Linework)", C::Tools, {}},
    {A::ToolLineworkCurve, "tool.linework_curve", "Curva (Linework)", C::Tools, {}},
    {A::ToolLineworkLine, "tool.linework_line", "Linha (Linework)", C::Tools, {}},
    {A::ToolSelectPen, "tool.select_pen", "Caneta de Seleção", C::Tools, {}},
    {A::ToolSelectEraser, "tool.select_eraser", "Borracha de Seleção", C::Tools, {}},
    {A::ToolRuler, "tool.ruler", "Régua / Perspectiva", C::Tools, {}},
    {A::ToolLiquify, "tool.liquify", "Liquify", C::Tools, {}},
    {A::ToolShape, "tool.shape", "Formas", C::Tools, {}},

    {A::ToggleEraser, "paint.toggle_eraser", "Alternar borracha", C::Painting, {"E", nullptr, nullptr}},
    {A::SwapColors, "paint.swap_colors", "Trocar cor principal/secundária", C::Painting, {"X", nullptr, nullptr}},
    {A::ToggleTransparent, "paint.toggle_transparent", "Alternar cor transparente", C::Painting, {"C", nullptr, nullptr}},
    {A::ToggleGuide, "paint.toggle_guide", "Ligar/desligar guia do traço (régua, perspectiva)", C::Painting, {}},
    {A::ToggleSymmetry, "paint.toggle_symmetry", "Ligar/desligar simetria do traço", C::Painting, {}},
    // F43e: cor pelo teclado. Sem tecla de fábrica: quem quiser escolhe em Preferências → Atalhos.
    {A::ColorHueDown, "paint.color_hue_down", "Cor: diminuir matiz", C::Painting, {}},
    {A::ColorHueUp, "paint.color_hue_up", "Cor: aumentar matiz", C::Painting, {}},
    {A::ColorSaturationDown, "paint.color_saturation_down", "Cor: diminuir saturação", C::Painting, {}},
    {A::ColorSaturationUp, "paint.color_saturation_up", "Cor: aumentar saturação", C::Painting, {}},
    {A::ColorValueDown, "paint.color_value_down", "Cor: diminuir brilho", C::Painting, {}},
    {A::ColorValueUp, "paint.color_value_up", "Cor: aumentar brilho", C::Painting, {}},
    // [ e ] eram fixos no canvas antes de entrarem aqui. Shift+[ chega como Shift+{ na maioria dos
    // teclados (US e ABNT2); os dois ficam registrados para nao cair no [ sem Shift.
    {A::BrushSizeDown, "paint.brush_size_down", "Diminuir tamanho do pincel", C::Painting, {"[", nullptr, nullptr}},
    {A::BrushSizeUp, "paint.brush_size_up", "Aumentar tamanho do pincel", C::Painting, {"]", nullptr, nullptr}},
    {A::BrushDensityDown, "paint.brush_density_down", "Diminuir densidade do pincel", C::Painting, {}},
    {A::BrushDensityUp, "paint.brush_density_up", "Aumentar densidade do pincel", C::Painting, {}},
    {A::BrushHardnessDown, "paint.brush_hardness_down", "Diminuir dureza do pincel", C::Painting, {"Shift+{", "Shift+[", nullptr}},
    {A::BrushHardnessUp, "paint.brush_hardness_up", "Aumentar dureza do pincel", C::Painting, {"Shift+}", "Shift+]", nullptr}},
    {A::BrushDensity10, "paint.brush_density_10", "Densidade do pincel 10%", C::Painting, {"1", nullptr, nullptr}},
    {A::BrushDensity20, "paint.brush_density_20", "Densidade do pincel 20%", C::Painting, {"2", nullptr, nullptr}},
    {A::BrushDensity30, "paint.brush_density_30", "Densidade do pincel 30%", C::Painting, {"3", nullptr, nullptr}},
    {A::BrushDensity40, "paint.brush_density_40", "Densidade do pincel 40%", C::Painting, {"4", nullptr, nullptr}},
    {A::BrushDensity50, "paint.brush_density_50", "Densidade do pincel 50%", C::Painting, {"5", nullptr, nullptr}},
    {A::BrushDensity60, "paint.brush_density_60", "Densidade do pincel 60%", C::Painting, {"6", nullptr, nullptr}},
    {A::BrushDensity70, "paint.brush_density_70", "Densidade do pincel 70%", C::Painting, {"7", nullptr, nullptr}},
    {A::BrushDensity80, "paint.brush_density_80", "Densidade do pincel 80%", C::Painting, {"8", nullptr, nullptr}},
    {A::BrushDensity90, "paint.brush_density_90", "Densidade do pincel 90%", C::Painting, {"9", nullptr, nullptr}},
    {A::BrushDensity100, "paint.brush_density_100", "Densidade do pincel 100%", C::Painting, {"0", nullptr, nullptr}},

    {A::FileNew, "file.new", "Novo Canvas", C::File, {"Ctrl+N", nullptr, nullptr}},
    {A::FileOpen, "file.open", "Abrir", C::File, {"Ctrl+O", nullptr, nullptr}},
    {A::FileSave, "file.save", "Salvar", C::File, {"Ctrl+S", nullptr, nullptr}},
    {A::FileSaveAs, "file.save_as", "Salvar Como", C::File, {"Ctrl+Shift+S", nullptr, nullptr}},
    {A::FileExport, "file.export", "Exportar Imagem", C::File, {"Ctrl+E", nullptr, nullptr}},
    {A::FileCloseTab, "file.close_tab", "Fechar Aba", C::File, {"Ctrl+W", nullptr, nullptr}},
    {A::FileImport, "file.import", "Importar Imagem como Camada", C::File, {"Ctrl+Shift+O", nullptr, nullptr}},
    {A::FileQuit, "file.quit", "Sair", C::File, {"Ctrl+Q", nullptr, nullptr}},

    {A::EditUndo, "edit.undo", "Desfazer", C::Edit, {"Ctrl+Z", nullptr, nullptr}},
    {A::EditRedo, "edit.redo", "Refazer", C::Edit, {"Ctrl+Y", "Ctrl+Shift+Z", nullptr}},
    {A::EditCut, "edit.cut", "Recortar", C::Edit, {}, QKeySequence::Cut},
    {A::EditCopy, "edit.copy", "Copiar", C::Edit, {}, QKeySequence::Copy},
    {A::EditPaste, "edit.paste", "Colar", C::Edit, {}, QKeySequence::Paste},
    {A::EditTransform, "edit.transform", "Transformação Livre", C::Edit, {"Ctrl+T", nullptr, nullptr}},
    {A::EditGroup, "edit.group", "Agrupar / Desagrupar", C::Edit, {"Ctrl+G", nullptr, nullptr}},
    {A::NudgeLeft, "edit.nudge_left", "Mover 1 px para a esquerda", C::Edit, {"Left", nullptr, nullptr}},
    {A::NudgeRight, "edit.nudge_right", "Mover 1 px para a direita", C::Edit, {"Right", nullptr, nullptr}},
    {A::NudgeUp, "edit.nudge_up", "Mover 1 px para cima", C::Edit, {"Up", nullptr, nullptr}},
    {A::NudgeDown, "edit.nudge_down", "Mover 1 px para baixo", C::Edit, {"Down", nullptr, nullptr}},
    {A::NudgeLeftLarge, "edit.nudge_left_large", "Mover 10 px para a esquerda", C::Edit, {"Shift+Left", nullptr, nullptr}},
    {A::NudgeRightLarge, "edit.nudge_right_large", "Mover 10 px para a direita", C::Edit, {"Shift+Right", nullptr, nullptr}},
    {A::NudgeUpLarge, "edit.nudge_up_large", "Mover 10 px para cima", C::Edit, {"Shift+Up", nullptr, nullptr}},
    {A::NudgeDownLarge, "edit.nudge_down_large", "Mover 10 px para baixo", C::Edit, {"Shift+Down", nullptr, nullptr}},

    {A::SelectAll, "select.all", "Selecionar Tudo", C::Selection, {"Ctrl+A", nullptr, nullptr}},
    {A::SelectDeselect, "select.deselect", "Desmarcar", C::Selection, {"Ctrl+D", nullptr, nullptr}},
    {A::SelectInvert, "select.invert", "Inverter Seleção", C::Selection, {"Ctrl+Shift+I", nullptr, nullptr}},
    {A::SelectFill, "select.fill", "Preencher Seleção", C::Selection, {"Alt+Del", nullptr, nullptr}},
    {A::SelectClear, "select.clear", "Limpar Conteúdo", C::Selection, {"Del", nullptr, nullptr}},
    {A::SelectCrop, "select.crop", "Recortar pela Seleção", C::Selection, {}},

    {A::ViewZoomIn, "view.zoom_in", "Aumentar Zoom", C::View, {"Ctrl++", nullptr, nullptr}},
    {A::ViewZoomOut, "view.zoom_out", "Diminuir Zoom", C::View, {"Ctrl+-", nullptr, nullptr}},
    {A::ViewReset, "view.reset", "Resetar Vista (100%)", C::View, {"Home", nullptr, nullptr}},
    {A::ViewFlip, "view.flip", "Espelhar Horizontal", C::View, {"H", nullptr, nullptr}},
    {A::ViewResetRotation, "view.reset_rotation", "Resetar Rotação", C::View, {}},
    {A::ViewRotateCw, "view.rotate_cw", "Girar 90° Horário", C::View, {}},
    {A::ViewRotateCcw, "view.rotate_ccw", "Girar 90° Anti-horário", C::View, {}},
    {A::ViewFloatingCanvas, "view.floating_canvas", "Canvas Flutuante", C::View, {"Ctrl+Shift+F", nullptr, nullptr}},
    {A::ViewGrayscale, "view.grayscale", "Ver em Preto e Branco", C::View, {"Ctrl+Shift+K", nullptr, nullptr}},
    {A::ViewMaskTint, "view.mask_tint", "Máscara em Vermelho ao Pintar Nela", C::View, {"Ctrl+Shift+M", nullptr, nullptr}},
    {A::ViewMaskOnly, "view.mask_only", "Ver Só a Máscara", C::View, {"Ctrl+Alt+M", nullptr, nullptr}},

    {A::LayerNew, "layer.new", "Nova Camada", C::Layers, {"Ctrl+Shift+N", nullptr, nullptr}},
    {A::LayerNewGroup, "layer.new_group", "Novo Grupo", C::Layers, {}},
    {A::LayerMergeDown, "layer.merge_down", "Mesclar Camada Abaixo", C::Layers, {}},
    {A::LayerMergeVisible, "layer.merge_visible", "Mesclar Visíveis", C::Layers, {}},
    {A::LayerFlatten, "layer.flatten", "Achatar Imagem", C::Layers, {}},
    {A::LayerDelete, "layer.delete", "Excluir Camada", C::Layers, {}},
    {A::LayerColor, "layer.color", "Alterar a cor da camada", C::Layers, {"Ctrl+Alt+B", nullptr, nullptr}},

    {A::FilterBrightnessContrast, "filter.brightness_contrast", "Brilho e Contraste", C::Filters, {"Ctrl+Shift+B", nullptr, nullptr}},
    {A::FilterHueSaturation, "filter.hue_saturation", "Matiz e Saturação", C::Filters, {"Ctrl+Shift+U", nullptr, nullptr}},
    {A::FilterGaussianBlur, "filter.gaussian_blur", "Desfoque Gaussiano", C::Filters, {"Ctrl+Shift+G", nullptr, nullptr}},

    {A::AppPreferences, "app.preferences", "Preferências", C::Application, {"Ctrl+,", nullptr, nullptr}},
    {A::AppLogs, "app.logs", "Ver Logs do Sistema", C::Application, {"F12", nullptr, nullptr}},
};

static_assert(std::size(kActions) == kShortcutActionCount,
              "toda ShortcutAction precisa de uma linha em kActions");

constexpr bool TableFollowsEnumOrder() {
    for (size_t i = 0; i < std::size(kActions); ++i) {
        if (static_cast<size_t>(kActions[i].action) != i) {
            return false;
        }
    }
    return true;
}

static_assert(TableFollowsEnumOrder(), "kActions precisa seguir a ordem de ShortcutAction");

struct ToolActionPair {
    ShortcutAction action;
    ToolId tool;
};

constexpr ToolActionPair kToolActions[] = {
    {A::ToolPen, ToolId::Pen},
    {A::ToolAirbrush, ToolId::Airbrush},
    {A::ToolBrush, ToolId::Brush},
    {A::ToolWater, ToolId::Water},
    {A::ToolMarker, ToolId::Marker},
    {A::ToolEraser, ToolId::Eraser},
    {A::ToolBlur, ToolId::Blur},
    {A::ToolSmudge, ToolId::Smudge},
    {A::ToolBinaryPen, ToolId::BinaryPen},
    {A::ToolBucket, ToolId::Bucket},
    {A::ToolGradient, ToolId::Gradient},
    {A::ToolCrop, ToolId::Crop},
    {A::ToolEyedropper, ToolId::Eyedropper},
    {A::ToolSelectRect, ToolId::SelectRect},
    {A::ToolSelectLasso, ToolId::SelectLasso},
    {A::ToolSelectWand, ToolId::SelectWand},
    {A::ToolMove, ToolId::Move},
    {A::ToolHand, ToolId::Hand},
    {A::ToolZoom, ToolId::Zoom},
    {A::ToolRotate, ToolId::Rotate},
    {A::ToolLineworkPen, ToolId::LineworkPen},
    {A::ToolLineworkEraser, ToolId::LineworkEraser},
    {A::ToolLineworkWeight, ToolId::LineworkWeight},
    {A::ToolLineworkColor, ToolId::LineworkColor},
    {A::ToolLineworkEdit, ToolId::LineworkEdit},
    {A::ToolLineworkPressure, ToolId::LineworkPressure},
    {A::ToolLineworkCurve, ToolId::LineworkCurve},
    {A::ToolLineworkLine, ToolId::LineworkLine},
    {A::ToolSelectPen, ToolId::SelectPen},
    {A::ToolSelectEraser, ToolId::SelectEraser},
    {A::ToolRuler, ToolId::Ruler},
    {A::ToolLiquify, ToolId::Liquify},
    {A::ToolShape, ToolId::Shape},
};

} // namespace

std::span<const ShortcutActionInfo> AllShortcutActions() noexcept {
    return kActions;
}

const ShortcutActionInfo& InfoOf(ShortcutAction action) noexcept {
    return kActions[static_cast<size_t>(action)];
}

std::optional<ShortcutAction> ShortcutActionFromKey(std::string_view key) noexcept {
    const auto* it = std::find_if(std::begin(kActions), std::end(kActions),
                                  [key](const ShortcutActionInfo& info) { return key == info.key; });
    if (it == std::end(kActions)) {
        return std::nullopt;
    }
    return it->action;
}

const char* CategoryLabel(ShortcutCategory category) noexcept {
    switch (category) {
        case C::Tools:
            return "Ferramentas";
        case C::Painting:
            return "Pintura";
        case C::File:
            return "Arquivo";
        case C::Edit:
            return "Editar";
        case C::Selection:
            return "Seleção";
        case C::View:
            return "Visualização";
        case C::Layers:
            return "Camadas";
        case C::Filters:
            return "Filtros";
        case C::Application:
            return "Aplicativo";
    }
    return "";
}

std::optional<NudgeDelta> NudgeOfShortcutAction(ShortcutAction action) noexcept {
    switch (action) {
        case A::NudgeLeft: return NudgeDelta{-kNudgeStepPx, 0};
        case A::NudgeRight: return NudgeDelta{kNudgeStepPx, 0};
        case A::NudgeUp: return NudgeDelta{0, -kNudgeStepPx};
        case A::NudgeDown: return NudgeDelta{0, kNudgeStepPx};
        case A::NudgeLeftLarge: return NudgeDelta{-kNudgeLargeStepPx, 0};
        case A::NudgeRightLarge: return NudgeDelta{kNudgeLargeStepPx, 0};
        case A::NudgeUpLarge: return NudgeDelta{0, -kNudgeLargeStepPx};
        case A::NudgeDownLarge: return NudgeDelta{0, kNudgeLargeStepPx};
        default: return std::nullopt;
    }
}

std::optional<ColorStep> ColorStepOfShortcutAction(ShortcutAction action) noexcept {
    constexpr double kPercentScale = 100;
    const double unit = kColorKeyStepPercent / kPercentScale;
    switch (action) {
        case A::ColorHueDown: return ColorStep{-kColorKeyHueStepDeg, 0, 0};
        case A::ColorHueUp: return ColorStep{kColorKeyHueStepDeg, 0, 0};
        case A::ColorSaturationDown: return ColorStep{0, -unit, 0};
        case A::ColorSaturationUp: return ColorStep{0, unit, 0};
        case A::ColorValueDown: return ColorStep{0, 0, -unit};
        case A::ColorValueUp: return ColorStep{0, 0, unit};
        default: return std::nullopt;
    }
}

std::optional<double> DensityOfShortcutAction(ShortcutAction action) noexcept {
    constexpr double kDensityPerAction = 0.1;   // BrushDensity10 = 10%, cada acao seguinte +10%
    const auto first = static_cast<int>(A::BrushDensity10);
    const auto last = static_cast<int>(A::BrushDensity100);
    const auto value = static_cast<int>(action);
    if (value < first || value > last) {
        return std::nullopt;
    }
    return (value - first + 1) * kDensityPerAction;
}

std::optional<ToolId> ToolOfShortcutAction(ShortcutAction action) noexcept {
    const auto* it = std::find_if(std::begin(kToolActions), std::end(kToolActions),
                                  [action](const ToolActionPair& p) { return p.action == action; });
    if (it == std::end(kToolActions)) {
        return std::nullopt;
    }
    return it->tool;
}

} // namespace Draw
