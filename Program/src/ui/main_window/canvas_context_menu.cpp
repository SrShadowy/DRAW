// Menu do clique direito no canvas, em semicírculo em volta do cursor. Gira e espelha a VISTA, nunca os
// pixels: o ângulo e o "Espelho" da barra acompanham, e a fatia "0°" volta ao normal. Girar e espelhar o
// desenho continua no menu Imagem (F51). A fatia do meio alterna entre a ferramenta atual e a borracha,
// como a tecla E.

#include "startmain.h"
#include "sheet_guides_menu.hpp"
#include "../brush/brush_icon_factory.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../common/radial_menu.hpp"
#include "../common/ui_icons.hpp"
#include "../theme/theme.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include <QAction>
#include <QCoreApplication>

namespace {

constexpr int kIconSourcePx = 48;   // o dobro do tamanho na tela, para monitor de alta densidade

QString Text(const char* source) {
    return QCoreApplication::translate("CanvasContextMenu", source);
}

// `apply` roda depois de o menu fechar.
template <typename ApplyFn>
QAction* AddViewAction(Draw::RadialMenu& menu, Draw::CanvasWidget& canvas, const char* text, const QIcon& icon,
                       ApplyFn apply) {
    auto* action = new QAction(icon, Text(text), &menu);
    QObject::connect(action, &QAction::triggered, &canvas, apply);
    menu.addAction(action);
    return action;
}

void AddEraserToggle(Draw::RadialMenu& menu, Draw::ToolPanelWidget& panel) {
    const bool erasing = panel.IsErasing();
    const Draw::ToolId eraser = panel.IsVectorMode() ? Draw::ToolId::LineworkEraser : Draw::ToolId::Eraser;
    const Draw::ToolId target = erasing ? panel.ToolBeforeEraser() : eraser;
    auto* action = new QAction(
        Draw::BrushIconFactory::GetIcon(target, kIconSourcePx),
        Text(erasing ? QT_TRANSLATE_NOOP("CanvasContextMenu", "Voltar da Borracha")
                     : QT_TRANSLATE_NOOP("CanvasContextMenu", "Trocar para a Borracha")),
        &menu);
    QObject::connect(action, &QAction::triggered, &panel, &Draw::ToolPanelWidget::ToggleEraser);
    menu.addAction(action);
}

} // namespace

void StartMain::ShowCanvasContextMenu(const QPoint& global_pos) {
    if (!ActiveCanvas() || !canvas_widget_) {
        return;
    }
    if (Draw::SheetGuidesMenu::ShowForGuideAt(*canvas_widget_, global_pos) ||
        Draw::SheetGuidesMenu::ShowForRulerAt(*canvas_widget_, global_pos)) {
        return;
    }
    using Draw::CanvasOrientation;
    using Draw::UiIcons;
    const QColor color(Draw::Theme::Active().colors.text.primary);
    Draw::CanvasWidget& canvas = *canvas_widget_;
    auto* menu = new Draw::RadialMenu(&canvas);
    const QPointF anchor = canvas.mapFromGlobal(QPointF(global_pos));   // a vista gira em volta do clique
    const auto add = [&](const char* text, const QIcon& icon, CanvasOrientation op) {
        return AddViewAction(*menu, canvas, text, icon, [&canvas, op, anchor]() { canvas.ReorientView(op, anchor); });
    };

    // Na ordem do arco. A do meio é a de mais uso no traço: a mão chega indo reto.
    add(QT_TRANSLATE_NOOP("CanvasContextMenu", "Girar a Vista 90° Anti-horário"),
        UiIcons::QuarterTurn(false, color, kIconSourcePx), CanvasOrientation::RotateCcw);
    add(QT_TRANSLATE_NOOP("CanvasContextMenu", "Espelhar a Vista na Vertical"),
        UiIcons::Flip(Qt::Vertical, color, kIconSourcePx), CanvasOrientation::FlipVertical);
    add(QT_TRANSLATE_NOOP("CanvasContextMenu", "Espelhar a Vista na Horizontal"),
        UiIcons::Flip(Qt::Horizontal, color, kIconSourcePx), CanvasOrientation::FlipHorizontal);
    if (auto* panel = GetToolPanelWidget()) {
        AddEraserToggle(*menu, *panel);
    }
    AddViewAction(*menu, canvas, QT_TRANSLATE_NOOP("CanvasContextMenu", "Voltar a Vista ao Normal"), QIcon(),
                  [&canvas, anchor]() { canvas.ResetViewOrientation(anchor); })->setIconText(QStringLiteral("0°"));
    add(QT_TRANSLATE_NOOP("CanvasContextMenu", "Girar a Vista 180°"), QIcon(), CanvasOrientation::Rotate180)
        ->setIconText(QStringLiteral("180°"));
    add(QT_TRANSLATE_NOOP("CanvasContextMenu", "Girar a Vista 90° Horário"),
        UiIcons::QuarterTurn(true, color, kIconSourcePx), CanvasOrientation::RotateCw);
    menu->Popup(global_pos);
}
