#include "stroke_aids.hpp"

#include "../canvas/canvas_guide_handler.hpp"
#include "../canvas/canvas_symmetry_handler.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "piece_icons.hpp"
#include <QComboBox>
#include <QMenu>
#include <functional>

namespace Draw::Zones {

namespace {

QToolButton* MakeSwitch(const QString& icon, const QString& name, const QString& hint, QWidget* parent) {
    auto* button = new PieceButton(icon, name, hint, parent);
    button->setCheckable(true);
    return button;
}

// Os tipos do painel, menos o "Desligada" (que é o próprio botão).
// `more` acrescenta o que mais o menu tiver, depois dos tipos.
void AddKinds(QToolButton& button, QComboBox& kinds, const std::function<void()>& picked,
              const std::function<void(QMenu&)>& more = {}) {
    auto* menu = new QMenu(&button);
    QObject::connect(menu, &QMenu::aboutToShow, menu, [menu, picked, more, list = &kinds]() {
        menu->clear();
        for (int i = 1; i < list->count(); ++i) {
            QAction* action = menu->addAction(list->itemText(i));
            action->setCheckable(true);
            action->setChecked(i == list->currentIndex());
            QObject::connect(action, &QAction::triggered, list, [list, picked, i]() {
                list->setCurrentIndex(i);
                emit list->activated(i);   // o painel só ouve a escolha da pessoa
                picked();
            });
        }
        if (more) {
            more(*menu);
        }
    });
    button.setMenu(menu);
    button.setPopupMode(QToolButton::MenuButtonPopup);
}

} // namespace

QToolButton* MakePressureSwitch(CanvasWidget& canvas, QWidget* parent) {
    QToolButton* button = MakeSwitch(QStringLiteral("press"), UiText::tr("Pressão"),
                                     UiText::tr("A força da caneta muda o traço. Desligada, ele sai sempre cheio."), parent);
    button->setChecked(true);
    QObject::connect(button, &QToolButton::toggled, &canvas, &CanvasWidget::SetPenPressureOn);
    return button;
}

QToolButton* MakeSymmetrySwitch(CanvasWidget& canvas, ToolPanelWidget& panel, QWidget* parent) {
    QToolButton* button = MakeSwitch(QStringLiteral("simet"), UiText::tr("Simetria"),
                                     UiText::tr("Repete cada traço do outro lado. A setinha escolhe o tipo."), parent);
    const auto show = [button](const SymmetrySettings& settings) {
        button->setChecked(settings.mode != SymmetryMode::Off);
    };
    const auto lines = [&canvas](QMenu& menu) {
        if (CanvasSymmetryHandler::Settings(canvas).mode != SymmetryMode::LooseLines) {
            return;
        }
        menu.addSeparator();
        menu.addAction(UiText::tr("Nova Linha de Espelho"), &canvas,
                       [&canvas]() { CanvasSymmetryHandler::AddLooseLine(canvas); });
        menu.addAction(UiText::tr("Excluir Linha Escolhida"), &canvas,
                       [&canvas]() { CanvasSymmetryHandler::RemoveSelectedLooseLine(canvas); });
    };
    AddKinds(*button, *panel.SymmetryCombo(), []() {}, lines);
    QObject::connect(button, &QToolButton::clicked, &canvas, [&canvas, show]() {
        CanvasSymmetryHandler::Toggle(canvas);
        show(CanvasSymmetryHandler::Settings(canvas));
    });
    QObject::connect(&canvas, &CanvasWidget::symmetryChanged, button, show);
    show(CanvasSymmetryHandler::Settings(canvas));
    return button;
}

QToolButton* MakeGuideSwitch(CanvasWidget& canvas, ToolPanelWidget& panel, QWidget* parent) {
    QToolButton* button = MakeSwitch(QStringLiteral("guia"), UiText::tr("Guia"),
                                     UiText::tr("Prende o traço à régua, à elipse, à curva ou à perspectiva. A setinha escolhe o tipo."), parent);
    const auto show = [button](GuideKind kind) { button->setChecked(kind != GuideKind::Off); };
    const auto offer_ruler = [&canvas, &panel]() {
        const StrokeGuide& guide = CanvasGuideHandler::Guide(canvas);
        if (guide.AwaitsRuler()) {
            panel.SelectTool(ToolId::Ruler);
        }
    };
    const auto removals = [&canvas](QMenu& menu) {
        const StrokeGuide& guide = CanvasGuideHandler::Guide(canvas);
        if (!IsRuler(guide.kind) || guide.rulers.empty()) {
            return;
        }
        menu.addSeparator();
        QAction* one = menu.addAction(UiText::tr("Excluir Régua Escolhida"), &canvas,
                                      [&canvas]() { CanvasGuideHandler::RemoveSelectedRuler(canvas); });
        one->setEnabled(guide.Selected() != nullptr);
        menu.addAction(UiText::tr("Excluir Todas as Réguas"), &canvas,
                       [&canvas]() { CanvasGuideHandler::RemoveAllRulers(canvas); });
    };
    AddKinds(*button, *panel.GuideKindCombo(), offer_ruler, removals);
    QObject::connect(button, &QToolButton::clicked, &canvas, [&canvas, show, offer_ruler]() {
        CanvasGuideHandler::Toggle(canvas);
        show(CanvasGuideHandler::Guide(canvas).kind);
        offer_ruler();
    });
    QObject::connect(&canvas, &CanvasWidget::guideKindChanged, button, show);
    show(CanvasGuideHandler::Guide(canvas).kind);
    return button;
}

} // namespace Draw::Zones
