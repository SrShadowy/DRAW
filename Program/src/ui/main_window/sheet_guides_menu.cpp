#include "sheet_guides_menu.hpp"
#include "startmain.h"
#include "ui_startmain.h"
#include "../canvas/canvas_rulers.hpp"
#include "../canvas/canvas_guide_handler.hpp"
#include "../canvas/canvas_sheet_guide_handler.hpp"
#include "../canvas/canvas_symmetry_handler.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include "../dialogs/sheet_margins_dialog.hpp"
#include <QMenu>

namespace Draw {

namespace {

using Handler = CanvasSheetGuideHandler;

// `change` mexe na cópia das opções guardadas; o store grava depois de uma pausa.
template <typename Change>
void UpdateStored(::StartMain& window, Change change) {
    SheetGuideSettings settings = window.SettingsStore().Settings().sheet_guides;
    change(settings);
    window.SettingsStore().UpdateSheetGuides(settings);
}

void OpenMarginsDialog(::StartMain& window) {
    CanvasWidget& canvas = *window.GetCanvasWidget();
    const std::shared_ptr<Canvas> sheet = canvas.GetCanvas();
    if (!sheet) {
        return;
    }
    const SheetMargins before = Handler::Guides(canvas).margins;
    const bool was_visible = Handler::State(canvas).visible;
    Handler::SetVisible(canvas, true);   // sem isto a prévia na folha não apareceria
    SheetMarginsDialog dialog(before, window.SettingsStore().Settings().sheet_guides.templates, sheet->Width(),
                              sheet->Height(), sheet->DPI(), &window);
    QObject::connect(&dialog, &SheetMarginsDialog::marginsChanged, &canvas,
                     [&canvas](const SheetMargins& margins) { Handler::SetMargins(canvas, margins); });
    QObject::connect(&dialog, &SheetMarginsDialog::modelsChanged, &window,
                     [&window](const std::vector<MarginTemplate>& own) {
                         UpdateStored(window, [&own](SheetGuideSettings& s) { s.templates = own; });
                     });
    if (dialog.exec() != QDialog::Accepted) {
        Handler::SetMargins(canvas, before);
        Handler::SetVisible(canvas, was_visible);
    }
}

} // namespace

void SheetGuidesMenu::Install(::StartMain& window, Ui::StartMain& ui) {
    CanvasWidget* canvas = window.GetCanvasWidget();
    if (!canvas) {
        return;
    }
    auto* rulers = new CanvasRulers(*canvas);   // o canvas é o dono

    const auto on = [&window](QAction* action, auto slot) {
        QObject::connect(action, &QAction::triggered, &window, slot);
    };
    on(ui.actionMostrarReguas, [&window, rulers](bool shown) {
        rulers->SetShown(shown);
        UpdateStored(window, [shown](SheetGuideSettings& s) { s.rulers = shown; });
    });
    on(ui.actionMostrarGuias, [canvas](bool shown) { Handler::SetVisible(*canvas, shown); });
    on(ui.actionEncaixarGuias, [canvas](bool snap) { Handler::SetSnap(*canvas, snap); });
    on(ui.actionTravarGuias, [canvas](bool locked) { Handler::SetLocked(*canvas, locked); });
    on(ui.actionGuiaVertical, [canvas]() { Handler::AddAtCenter(*canvas, SheetAxis::Vertical); });
    on(ui.actionGuiaHorizontal, [canvas]() { Handler::AddAtCenter(*canvas, SheetAxis::Horizontal); });
    on(ui.actionLimparGuias, [canvas]() { Handler::ClearLines(*canvas); });
    on(ui.actionMargensFolha, [&window]() { OpenMarginsDialog(window); });

    // O canvas também muda as opções (puxar uma guia escondida a mostra): os itens e o disco seguem.
    const auto sync = [&window, canvas, &ui]() {
        const CanvasSheetGuideState& state = Handler::State(*canvas);
        const SheetGuides& guides = Handler::Guides(*canvas);
        ui.actionMostrarGuias->setChecked(state.visible);
        ui.actionEncaixarGuias->setChecked(state.snap);
        ui.actionTravarGuias->setChecked(state.locked);
        ui.actionLimparGuias->setEnabled(!guides.vertical.empty() || !guides.horizontal.empty());
        UpdateStored(window, [&state](SheetGuideSettings& s) {
            s.visible = state.visible;
            s.snap = state.snap;
        });
    };
    const auto apply = [&window, canvas, rulers, &ui]() {
        const SheetGuideSettings settings = window.SettingsStore().Settings().sheet_guides;
        rulers->SetShown(settings.rulers);
        ui.actionMostrarReguas->setChecked(settings.rulers);
        // Uma de cada vez avisaria com a outra ainda antiga, e o aviso grava as duas.
        Handler::SetOptions(*canvas, settings.visible, settings.snap);
    };
    QObject::connect(canvas, &CanvasWidget::sheetGuidesChanged, &window, sync);
    QObject::connect(&window.SettingsStore(), &UserSettingsStore::settingsChanged, &window, apply);
    apply();
    sync();
}

bool SheetGuidesMenu::ShowForGuideAt(CanvasWidget& canvas, const QPoint& global_pos) {
    const Vec2 at = canvas.MapScreenToCanvas(canvas.mapFromGlobal(QPointF(global_pos)));
    const std::optional<Handler::Hit> guide = Handler::HitTest(canvas, at);
    if (!guide) {
        return false;
    }
    auto* menu = new QMenu(&canvas);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setObjectName(QStringLiteral("menuGuia"));
    menu->addAction(UiText::tr("Transformar em Régua"), &canvas,
                    [&canvas, guide]() { Handler::TurnIntoRuler(canvas, *guide); });
    menu->addAction(UiText::tr("Excluir Guia"), &canvas, [&canvas, guide]() { Handler::Remove(canvas, *guide); });
    menu->popup(global_pos);
    return true;
}

bool SheetGuidesMenu::ShowForRulerAt(CanvasWidget& canvas, const QPoint& global_pos) {
    const Vec2 at = canvas.MapScreenToCanvas(canvas.mapFromGlobal(QPointF(global_pos)));
    const std::optional<size_t> ruler = CanvasGuideHandler::RulerAt(canvas, at);
    const std::optional<size_t> mirror = CanvasSymmetryHandler::LooseLineAt(canvas, at);
    if (!ruler && !mirror) {
        return false;
    }
    auto* menu = new QMenu(&canvas);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setObjectName(QStringLiteral("menuRegua"));
    if (ruler) {
        menu->addAction(UiText::tr("Excluir Régua"), &canvas,
                        [&canvas, ruler]() { CanvasGuideHandler::RemoveRuler(canvas, *ruler); });
        menu->addAction(UiText::tr("Excluir Todas as Réguas"), &canvas,
                        [&canvas]() { CanvasGuideHandler::RemoveAllRulers(canvas); });
    }
    if (mirror) {
        menu->addAction(UiText::tr("Excluir Linha de Espelho"), &canvas,
                        [&canvas, mirror]() { CanvasSymmetryHandler::RemoveLooseLine(canvas, *mirror); });
    }
    menu->popup(global_pos);
    return true;
}

} // namespace Draw
