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

    {A::ToggleEraser, "paint.toggle_eraser", "Alternar borracha", C::Painting, {"E", nullptr, nullptr}},
    {A::SwapColors, "paint.swap_colors", "Trocar cor principal/secundária", C::Painting, {"X", nullptr, nullptr}},
    {A::ToggleTransparent, "paint.toggle_transparent", "Alternar cor transparente", C::Painting, {"C", nullptr, nullptr}},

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

    {A::LayerNew, "layer.new", "Nova Camada", C::Layers, {"Ctrl+Shift+N", nullptr, nullptr}},
    {A::LayerNewGroup, "layer.new_group", "Novo Grupo", C::Layers, {}},
    {A::LayerMergeDown, "layer.merge_down", "Mesclar Camada Abaixo", C::Layers, {}},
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

std::optional<ToolId> ToolOfShortcutAction(ShortcutAction action) noexcept {
    const auto* it = std::find_if(std::begin(kToolActions), std::end(kToolActions),
                                  [action](const ToolActionPair& p) { return p.action == action; });
    if (it == std::end(kToolActions)) {
        return std::nullopt;
    }
    return it->tool;
}

} // namespace Draw
