#include "shortcut_actions.hpp"
#include "../../core/base/ui_text_mark.hpp"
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
    {A::ToolPen, "tool.pen", DRAW_UI_TEXT("Draw::UiText", "Caneta"), C::Tools, {"P", nullptr, nullptr}},
    {A::ToolAirbrush, "tool.airbrush", DRAW_UI_TEXT("Draw::UiText", "Aerógrafo"), C::Tools, {}},
    {A::ToolBrush, "tool.brush", DRAW_UI_TEXT("Draw::UiText", "Pincel"), C::Tools, {"B", nullptr, nullptr}},
    {A::ToolWater, "tool.water", DRAW_UI_TEXT("Draw::UiText", "Pincel d'Água"), C::Tools, {}},
    {A::ToolMarker, "tool.marker", DRAW_UI_TEXT("Draw::UiText", "Marcador"), C::Tools, {}},
    {A::ToolEraser, "tool.eraser", DRAW_UI_TEXT("Draw::UiText", "Borracha"), C::Tools, {}},
    {A::ToolBlur, "tool.blur", DRAW_UI_TEXT("Draw::UiText", "Desfoque"), C::Tools, {}},
    {A::ToolSmudge, "tool.smudge", DRAW_UI_TEXT("Draw::UiText", "Borrão (Dedo)"), C::Tools, {}},
    {A::ToolBinaryPen, "tool.binary_pen", DRAW_UI_TEXT("Draw::UiText", "Linha Binária"), C::Tools, {}},
    {A::ToolBucket, "tool.bucket", DRAW_UI_TEXT("Draw::UiText", "Balde"), C::Tools, {"G", nullptr, nullptr}},
    {A::ToolGradient, "tool.gradient", DRAW_UI_TEXT("Draw::UiText", "Gradiente"), C::Tools, {}},
    {A::ToolCrop, "tool.crop", DRAW_UI_TEXT("Draw::UiText", "Recorte"), C::Tools, {}},
    {A::ToolEyedropper, "tool.eyedropper", DRAW_UI_TEXT("Draw::UiText", "Conta-gotas"), C::Tools, {"I", nullptr, nullptr}},
    {A::ToolSelectRect, "tool.select_rect", DRAW_UI_TEXT("Draw::UiText", "Seleção Retangular"), C::Tools, {"M", nullptr, nullptr}},
    {A::ToolSelectLasso, "tool.select_lasso", DRAW_UI_TEXT("Draw::UiText", "Laço"), C::Tools, {"S", "L", nullptr}},
    {A::ToolSelectWand, "tool.select_wand", DRAW_UI_TEXT("Draw::UiText", "Varinha"), C::Tools, {"W", nullptr, nullptr}},
    {A::ToolMove, "tool.move", DRAW_UI_TEXT("Draw::UiText", "Mover Camada"), C::Tools, {"V", nullptr, nullptr}},
    {A::ToolHand, "tool.hand", DRAW_UI_TEXT("Draw::UiText", "Mão (Pan)"), C::Tools, {}},
    {A::ToolZoom, "tool.zoom", DRAW_UI_TEXT("Draw::UiText", "Zoom"), C::Tools, {}},
    {A::ToolRotate, "tool.rotate", DRAW_UI_TEXT("Draw::UiText", "Rotacionar"), C::Tools, {}},
    {A::ToolLineworkPen, "tool.linework_pen", DRAW_UI_TEXT("Draw::UiText", "Caneta (Linework)"), C::Tools, {}},
    {A::ToolLineworkEraser, "tool.linework_eraser", DRAW_UI_TEXT("Draw::UiText", "Borracha (Linework)"), C::Tools, {}},
    {A::ToolLineworkWeight, "tool.linework_weight", DRAW_UI_TEXT("Draw::UiText", "Espessura do Traço (Linework)"), C::Tools, {}},
    {A::ToolLineworkColor, "tool.linework_color", DRAW_UI_TEXT("Draw::UiText", "Cor do Traço (Linework)"), C::Tools, {}},
    {A::ToolLineworkEdit, "tool.linework_edit", DRAW_UI_TEXT("Draw::UiText", "Editar Nós (Linework)"), C::Tools, {}},
    {A::ToolLineworkPressure, "tool.linework_pressure", DRAW_UI_TEXT("Draw::UiText", "Pressão do Nó (Linework)"), C::Tools, {}},
    {A::ToolLineworkCurve, "tool.linework_curve", DRAW_UI_TEXT("Draw::UiText", "Curva (Linework)"), C::Tools, {}},
    {A::ToolLineworkLine, "tool.linework_line", DRAW_UI_TEXT("Draw::UiText", "Linha (Linework)"), C::Tools, {}},
    {A::ToolSelectPen, "tool.select_pen", DRAW_UI_TEXT("Draw::UiText", "Caneta de Seleção"), C::Tools, {}},
    {A::ToolSelectEraser, "tool.select_eraser", DRAW_UI_TEXT("Draw::UiText", "Borracha de Seleção"), C::Tools, {}},
    {A::ToolRuler, "tool.ruler", DRAW_UI_TEXT("Draw::UiText", "Régua / Perspectiva"), C::Tools, {}},
    {A::ToolLiquify, "tool.liquify", DRAW_UI_TEXT("Draw::UiText", "Liquify"), C::Tools, {}},
    {A::ToolShape, "tool.shape", DRAW_UI_TEXT("Draw::UiText", "Formas"), C::Tools, {}},

    {A::ToggleEraser, "paint.toggle_eraser", DRAW_UI_TEXT("Draw::UiText", "Alternar borracha"), C::Painting, {"E", nullptr, nullptr}},
    {A::SwapColors, "paint.swap_colors", DRAW_UI_TEXT("Draw::UiText", "Trocar cor principal/secundária"), C::Painting, {"X", nullptr, nullptr}},
    {A::ToggleTransparent, "paint.toggle_transparent", DRAW_UI_TEXT("Draw::UiText", "Alternar cor transparente"), C::Painting, {"C", nullptr, nullptr}},
    {A::ToggleGuide, "paint.toggle_guide", DRAW_UI_TEXT("Draw::UiText", "Ligar/desligar guia do traço (régua, perspectiva)"), C::Painting, {}},
    {A::ToggleSymmetry, "paint.toggle_symmetry", DRAW_UI_TEXT("Draw::UiText", "Ligar/desligar simetria do traço"), C::Painting, {}},
    // F43e: cor pelo teclado. Sem tecla de fábrica: quem quiser escolhe em Preferências → Atalhos.
    {A::ColorHueDown, "paint.color_hue_down", DRAW_UI_TEXT("Draw::UiText", "Cor: diminuir matiz"), C::Painting, {}},
    {A::ColorHueUp, "paint.color_hue_up", DRAW_UI_TEXT("Draw::UiText", "Cor: aumentar matiz"), C::Painting, {}},
    {A::ColorSaturationDown, "paint.color_saturation_down", DRAW_UI_TEXT("Draw::UiText", "Cor: diminuir saturação"), C::Painting, {}},
    {A::ColorSaturationUp, "paint.color_saturation_up", DRAW_UI_TEXT("Draw::UiText", "Cor: aumentar saturação"), C::Painting, {}},
    {A::ColorValueDown, "paint.color_value_down", DRAW_UI_TEXT("Draw::UiText", "Cor: diminuir brilho"), C::Painting, {}},
    {A::ColorValueUp, "paint.color_value_up", DRAW_UI_TEXT("Draw::UiText", "Cor: aumentar brilho"), C::Painting, {}},
    // [ e ] eram fixos no canvas antes de entrarem aqui. Shift+[ chega como Shift+{ na maioria dos
    // teclados (US e ABNT2); os dois ficam registrados para nao cair no [ sem Shift.
    {A::BrushSizeDown, "paint.brush_size_down", DRAW_UI_TEXT("Draw::UiText", "Diminuir tamanho do pincel"), C::Painting, {"[", nullptr, nullptr}},
    {A::BrushSizeUp, "paint.brush_size_up", DRAW_UI_TEXT("Draw::UiText", "Aumentar tamanho do pincel"), C::Painting, {"]", nullptr, nullptr}},
    {A::BrushDensityDown, "paint.brush_density_down", DRAW_UI_TEXT("Draw::UiText", "Diminuir densidade do pincel"), C::Painting, {}},
    {A::BrushDensityUp, "paint.brush_density_up", DRAW_UI_TEXT("Draw::UiText", "Aumentar densidade do pincel"), C::Painting, {}},
    {A::BrushHardnessDown, "paint.brush_hardness_down", DRAW_UI_TEXT("Draw::UiText", "Diminuir dureza do pincel"), C::Painting, {"Shift+{", "Shift+[", nullptr}},
    {A::BrushHardnessUp, "paint.brush_hardness_up", DRAW_UI_TEXT("Draw::UiText", "Aumentar dureza do pincel"), C::Painting, {"Shift+}", "Shift+]", nullptr}},
    {A::BrushDensity10, "paint.brush_density_10", DRAW_UI_TEXT("Draw::UiText", "Densidade do pincel 10%"), C::Painting, {"1", nullptr, nullptr}},
    {A::BrushDensity20, "paint.brush_density_20", DRAW_UI_TEXT("Draw::UiText", "Densidade do pincel 20%"), C::Painting, {"2", nullptr, nullptr}},
    {A::BrushDensity30, "paint.brush_density_30", DRAW_UI_TEXT("Draw::UiText", "Densidade do pincel 30%"), C::Painting, {"3", nullptr, nullptr}},
    {A::BrushDensity40, "paint.brush_density_40", DRAW_UI_TEXT("Draw::UiText", "Densidade do pincel 40%"), C::Painting, {"4", nullptr, nullptr}},
    {A::BrushDensity50, "paint.brush_density_50", DRAW_UI_TEXT("Draw::UiText", "Densidade do pincel 50%"), C::Painting, {"5", nullptr, nullptr}},
    {A::BrushDensity60, "paint.brush_density_60", DRAW_UI_TEXT("Draw::UiText", "Densidade do pincel 60%"), C::Painting, {"6", nullptr, nullptr}},
    {A::BrushDensity70, "paint.brush_density_70", DRAW_UI_TEXT("Draw::UiText", "Densidade do pincel 70%"), C::Painting, {"7", nullptr, nullptr}},
    {A::BrushDensity80, "paint.brush_density_80", DRAW_UI_TEXT("Draw::UiText", "Densidade do pincel 80%"), C::Painting, {"8", nullptr, nullptr}},
    {A::BrushDensity90, "paint.brush_density_90", DRAW_UI_TEXT("Draw::UiText", "Densidade do pincel 90%"), C::Painting, {"9", nullptr, nullptr}},
    {A::BrushDensity100, "paint.brush_density_100", DRAW_UI_TEXT("Draw::UiText", "Densidade do pincel 100%"), C::Painting, {"0", nullptr, nullptr}},
    {A::Favorite1, "paint.favorite_1", DRAW_UI_TEXT("Draw::UiText", "Pincel favorito 1"), C::Painting, {}},
    {A::Favorite2, "paint.favorite_2", DRAW_UI_TEXT("Draw::UiText", "Pincel favorito 2"), C::Painting, {}},
    {A::Favorite3, "paint.favorite_3", DRAW_UI_TEXT("Draw::UiText", "Pincel favorito 3"), C::Painting, {}},
    {A::Favorite4, "paint.favorite_4", DRAW_UI_TEXT("Draw::UiText", "Pincel favorito 4"), C::Painting, {}},
    {A::Favorite5, "paint.favorite_5", DRAW_UI_TEXT("Draw::UiText", "Pincel favorito 5"), C::Painting, {}},
    {A::Favorite6, "paint.favorite_6", DRAW_UI_TEXT("Draw::UiText", "Pincel favorito 6"), C::Painting, {}},
    {A::Favorite7, "paint.favorite_7", DRAW_UI_TEXT("Draw::UiText", "Pincel favorito 7"), C::Painting, {}},
    {A::Favorite8, "paint.favorite_8", DRAW_UI_TEXT("Draw::UiText", "Pincel favorito 8"), C::Painting, {}},
    {A::Favorite9, "paint.favorite_9", DRAW_UI_TEXT("Draw::UiText", "Pincel favorito 9"), C::Painting, {}},
    {A::Favorite10, "paint.favorite_10", DRAW_UI_TEXT("Draw::UiText", "Pincel favorito 10"), C::Painting, {}},

    {A::FileNew, "file.new", DRAW_UI_TEXT("Draw::UiText", "Novo Canvas"), C::File, {"Ctrl+N", nullptr, nullptr}},
    {A::FileOpen, "file.open", DRAW_UI_TEXT("Draw::UiText", "Abrir"), C::File, {"Ctrl+O", nullptr, nullptr}},
    {A::FileSave, "file.save", DRAW_UI_TEXT("Draw::UiText", "Salvar"), C::File, {"Ctrl+S", nullptr, nullptr}},
    {A::FileSaveAs, "file.save_as", DRAW_UI_TEXT("Draw::UiText", "Salvar Como"), C::File, {"Ctrl+Shift+S", nullptr, nullptr}},
    {A::FileExport, "file.export", DRAW_UI_TEXT("Draw::UiText", "Exportar Imagem"), C::File, {"Ctrl+E", nullptr, nullptr}},
    {A::FileCloseTab, "file.close_tab", DRAW_UI_TEXT("Draw::UiText", "Fechar Aba"), C::File, {"Ctrl+W", nullptr, nullptr}},
    {A::FileImport, "file.import", DRAW_UI_TEXT("Draw::UiText", "Importar Imagem como Camada"), C::File, {"Ctrl+Shift+O", nullptr, nullptr}},
    {A::FileQuit, "file.quit", DRAW_UI_TEXT("Draw::UiText", "Sair"), C::File, {"Ctrl+Q", nullptr, nullptr}},

    {A::EditUndo, "edit.undo", DRAW_UI_TEXT("Draw::UiText", "Desfazer"), C::Edit, {"Ctrl+Z", nullptr, nullptr}},
    {A::EditRedo, "edit.redo", DRAW_UI_TEXT("Draw::UiText", "Refazer"), C::Edit, {"Ctrl+Y", "Ctrl+Shift+Z", nullptr}},
    {A::EditCut, "edit.cut", DRAW_UI_TEXT("Draw::UiText", "Recortar Seleção"), C::Edit, {}, QKeySequence::Cut},
    {A::EditCopy, "edit.copy", DRAW_UI_TEXT("Draw::UiText", "Copiar"), C::Edit, {}, QKeySequence::Copy},
    {A::EditPaste, "edit.paste", DRAW_UI_TEXT("Draw::UiText", "Colar"), C::Edit, {}, QKeySequence::Paste},
    {A::EditTransform, "edit.transform", DRAW_UI_TEXT("Draw::UiText", "Transformação Livre"), C::Edit, {"Ctrl+T", nullptr, nullptr}},
    {A::EditGroup, "edit.group", DRAW_UI_TEXT("Draw::UiText", "Agrupar / Desagrupar"), C::Edit, {"Ctrl+G", nullptr, nullptr}},
    {A::NudgeLeft, "edit.nudge_left", DRAW_UI_TEXT("Draw::UiText", "Mover 1 px para a esquerda"), C::Edit, {"Left", nullptr, nullptr}},
    {A::NudgeRight, "edit.nudge_right", DRAW_UI_TEXT("Draw::UiText", "Mover 1 px para a direita"), C::Edit, {"Right", nullptr, nullptr}},
    {A::NudgeUp, "edit.nudge_up", DRAW_UI_TEXT("Draw::UiText", "Mover 1 px para cima"), C::Edit, {"Up", nullptr, nullptr}},
    {A::NudgeDown, "edit.nudge_down", DRAW_UI_TEXT("Draw::UiText", "Mover 1 px para baixo"), C::Edit, {"Down", nullptr, nullptr}},
    {A::NudgeLeftLarge, "edit.nudge_left_large", DRAW_UI_TEXT("Draw::UiText", "Mover 10 px para a esquerda"), C::Edit, {"Shift+Left", nullptr, nullptr}},
    {A::NudgeRightLarge, "edit.nudge_right_large", DRAW_UI_TEXT("Draw::UiText", "Mover 10 px para a direita"), C::Edit, {"Shift+Right", nullptr, nullptr}},
    {A::NudgeUpLarge, "edit.nudge_up_large", DRAW_UI_TEXT("Draw::UiText", "Mover 10 px para cima"), C::Edit, {"Shift+Up", nullptr, nullptr}},
    {A::NudgeDownLarge, "edit.nudge_down_large", DRAW_UI_TEXT("Draw::UiText", "Mover 10 px para baixo"), C::Edit, {"Shift+Down", nullptr, nullptr}},

    {A::SelectAll, "select.all", DRAW_UI_TEXT("Draw::UiText", "Selecionar Tudo"), C::Selection, {"Ctrl+A", nullptr, nullptr}},
    {A::SelectDeselect, "select.deselect", DRAW_UI_TEXT("Draw::UiText", "Desmarcar"), C::Selection, {"Ctrl+D", nullptr, nullptr}},
    {A::SelectInvert, "select.invert", DRAW_UI_TEXT("Draw::UiText", "Inverter Seleção"), C::Selection, {"Ctrl+Shift+I", nullptr, nullptr}},
    {A::SelectFill, "select.fill", DRAW_UI_TEXT("Draw::UiText", "Preencher Seleção"), C::Selection, {"Alt+Del", "Alt+Backspace", nullptr}},
    {A::SelectClear, "select.clear", DRAW_UI_TEXT("Draw::UiText", "Apagar Conteúdo"), C::Selection, {"Del", "Backspace", nullptr}},
    {A::SelectCrop, "select.crop", DRAW_UI_TEXT("Draw::UiText", "Cortar Canvas pela Seleção"), C::Selection, {}},

    {A::ViewZoomIn, "view.zoom_in", DRAW_UI_TEXT("Draw::UiText", "Aumentar Zoom"), C::View, {"Ctrl++", "Ctrl+=", nullptr}},
    {A::ViewZoomOut, "view.zoom_out", DRAW_UI_TEXT("Draw::UiText", "Diminuir Zoom"), C::View, {"Ctrl+-", "Ctrl+_", nullptr}},
    {A::ViewReset, "view.reset", DRAW_UI_TEXT("Draw::UiText", "Voltar a Vista a 100%"), C::View, {"Home", "Ctrl+0", nullptr}},
    {A::ViewFlip, "view.flip", DRAW_UI_TEXT("Draw::UiText", "Espelhar a Vista"), C::View, {"H", nullptr, nullptr}},
    {A::ViewResetRotation, "view.reset_rotation", DRAW_UI_TEXT("Draw::UiText", "Endireitar a Vista"), C::View, {}},
    {A::ViewRotateCw, "view.rotate_cw", DRAW_UI_TEXT("Draw::UiText", "Girar a Vista 90° Horário"), C::View, {}},
    {A::ViewRotateCcw, "view.rotate_ccw", DRAW_UI_TEXT("Draw::UiText", "Girar a Vista 90° Anti-horário"), C::View, {}},
    {A::ViewFloatingCanvas, "view.floating_canvas", DRAW_UI_TEXT("Draw::UiText", "Destacar Canvas em Janela"), C::View, {"Ctrl+Shift+F", nullptr, nullptr}},
    {A::ViewGrayscale, "view.grayscale", DRAW_UI_TEXT("Draw::UiText", "Ver em Preto e Branco"), C::View, {"Ctrl+Shift+K", nullptr, nullptr}},
    {A::ViewMaskTint, "view.mask_tint", DRAW_UI_TEXT("Draw::UiText", "Máscara em Vermelho ao Pintar Nela"), C::View, {"Ctrl+Shift+M", nullptr, nullptr}},
    {A::ViewMaskOnly, "view.mask_only", DRAW_UI_TEXT("Draw::UiText", "Ver Só a Máscara"), C::View, {"Ctrl+Alt+M", nullptr, nullptr}},
    {A::ViewRulers, "view.rulers", DRAW_UI_TEXT("Draw::UiText", "Mostrar Réguas"), C::View, {"Ctrl+R", nullptr, nullptr}},
    {A::ViewSheetGuides, "view.sheet_guides", DRAW_UI_TEXT("Draw::UiText", "Mostrar Guias e Margens"), C::View, {"Ctrl+;", nullptr, nullptr}},
    {A::ViewPerfMonitor, "view.perf_monitor", DRAW_UI_TEXT("Draw::UiText", "Mostrar Medidor de Desempenho"), C::View, {"F3", "F9", nullptr}},
    {A::ViewClassicInterface, "view.classic_interface", DRAW_UI_TEXT("Draw::UiText", "Voltar à Interface Clássico"), C::View, {"Ctrl+Alt+Home", nullptr, nullptr}},

    {A::LayerNew, "layer.new", DRAW_UI_TEXT("Draw::UiText", "Nova Camada"), C::Layers, {"Ctrl+Shift+N", nullptr, nullptr}},
    {A::LayerNewGroup, "layer.new_group", DRAW_UI_TEXT("Draw::UiText", "Novo Grupo"), C::Layers, {}},
    {A::LayerMergeDown, "layer.merge_down", DRAW_UI_TEXT("Draw::UiText", "Mesclar Camada Abaixo"), C::Layers, {}},
    {A::LayerMergeVisible, "layer.merge_visible", DRAW_UI_TEXT("Draw::UiText", "Mesclar Visíveis"), C::Layers, {}},
    {A::LayerFlatten, "layer.flatten", DRAW_UI_TEXT("Draw::UiText", "Achatar Imagem"), C::Layers, {}},
    {A::LayerDelete, "layer.delete", DRAW_UI_TEXT("Draw::UiText", "Excluir Camada"), C::Layers, {}},
    {A::LayerColor, "layer.color", DRAW_UI_TEXT("Draw::UiText", "Usar Cor da Camada"), C::Layers, {"Ctrl+Alt+B", nullptr, nullptr}},

    {A::FilterBrightnessContrast, "filter.brightness_contrast", DRAW_UI_TEXT("Draw::UiText", "Brilho e Contraste"), C::Filters, {"Ctrl+Shift+B", nullptr, nullptr}},
    {A::FilterHueSaturation, "filter.hue_saturation", DRAW_UI_TEXT("Draw::UiText", "Matiz e Saturação"), C::Filters, {"Ctrl+Shift+U", nullptr, nullptr}},
    {A::FilterGaussianBlur, "filter.gaussian_blur", DRAW_UI_TEXT("Draw::UiText", "Desfoque Gaussiano"), C::Filters, {"Ctrl+Shift+G", nullptr, nullptr}},

    {A::AppPreferences, "app.preferences", DRAW_UI_TEXT("Draw::UiText", "Preferências"), C::Application, {"Ctrl+,", nullptr, nullptr}},
    {A::AppLogs, "app.logs", DRAW_UI_TEXT("Draw::UiText", "Registro do Programa (logs)"), C::Application, {"F12", nullptr, nullptr}},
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
            return DRAW_UI_TEXT("Draw::UiText", "Ferramentas");
        case C::Painting:
            return DRAW_UI_TEXT("Draw::UiText", "Pintura");
        case C::File:
            return DRAW_UI_TEXT("Draw::UiText", "Arquivo");
        case C::Edit:
            return DRAW_UI_TEXT("Draw::UiText", "Editar");
        case C::Selection:
            return DRAW_UI_TEXT("Draw::UiText", "Seleção");
        case C::View:
            return DRAW_UI_TEXT("Draw::UiText", "Visualização");
        case C::Layers:
            return DRAW_UI_TEXT("Draw::UiText", "Camadas");
        case C::Filters:
            return DRAW_UI_TEXT("Draw::UiText", "Filtros");
        case C::Application:
            return DRAW_UI_TEXT("Draw::UiText", "Aplicativo");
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

std::optional<size_t> FavoriteOfShortcutAction(ShortcutAction action) noexcept {
    if (action < A::Favorite1 || action > A::Favorite10) {
        return std::nullopt;
    }
    return static_cast<size_t>(action) - static_cast<size_t>(A::Favorite1);
}

std::optional<ShortcutAction> ShortcutActionOfFavorite(size_t position) noexcept {
    const size_t value = static_cast<size_t>(A::Favorite1) + position;
    if (value > static_cast<size_t>(A::Favorite10)) {
        return std::nullopt;
    }
    return static_cast<ShortcutAction>(value);
}

std::optional<ToolId> ToolOfShortcutAction(ShortcutAction action) noexcept {
    const auto* it = std::find_if(std::begin(kToolActions), std::end(kToolActions),
                                  [action](const ToolActionPair& p) { return p.action == action; });
    if (it == std::end(kToolActions)) {
        return std::nullopt;
    }
    return it->tool;
}

bool LeavesDocumentAlone(ShortcutAction action) noexcept {
    switch (InfoOf(action).category) {
        case C::Tools:
            return true;   // a troca que confirma uma transformação abre transação, e a transação espera
        case C::Painting:
            return action != A::ToggleGuide && action != A::ToggleSymmetry;
        case C::View:
            return action != A::ViewFloatingCanvas && action != A::ViewClassicInterface;
        default:
            return action == A::AppLogs;
    }
}

} // namespace Draw
