#include "menu_builder.hpp"
#include "menu_icons.hpp"
#include "recent_files_menu.hpp"
#include "sheet_guides_menu.hpp"
#include "../coop/coop_controller.hpp"
#include "startmain.h"
#include "ui_startmain.h"
#include "../dialogs/about_dialog.hpp"
#include "../dialogs/log_viewer_dialog.hpp"
#include "../preferences/preferences_dialog.hpp"
#include "../dialogs/brightness_contrast_dialog.hpp"
#include "../dialogs/hue_saturation_dialog.hpp"
#include "../dialogs/gaussian_blur_dialog.hpp"
#include "../document/document_controller.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/layers/layer_tree.hpp"
#include "../common/menu_finish.hpp"
#include "../common/ui_text.hpp"
#include "../welcome/first_opening.hpp"
#include <QCoreApplication>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <utility>

namespace Draw {

namespace {

template <typename ReceiverT, typename SlotT>
void ConnectTriggered(QAction* action, ReceiverT* receiver, SlotT slot) {
    if (action && receiver) {
        QObject::connect(action, &QAction::triggered, receiver, slot);
    }
}

template <typename DialogT>
void RunLayerFilterDialog(StartMain& window) {
    if (window.GetCanvasWidget() && !window.GetCanvasWidget()->CoopCanEditActive()) {
        return;
    }
    if (auto canvas = window.ActiveCanvas()) {
        const Layer* active = canvas->ActiveLayer();
        if (active && IsLayerLocked(*canvas, *active)) {
            emit window.GetLayerPanelWidget()->actionRefused(
                UiText::tr("A camada, ou uma pasta em volta dela, está travada. Destrave para usar o filtro."));
            return;
        }
        if (active && !active->IsLinework()) {
            DialogT dlg(window, &window);
            dlg.exec();
        }
    }
}

void ConnectFileMenu(StartMain& window, Ui::StartMain* ui) {
    ConnectTriggered(ui->actionNovo, &window, &StartMain::OnNewFile);
    ConnectTriggered(ui->actionAbrir, &window, &StartMain::OnOpenFile);
    RecentFilesMenu::Install(window, *ui->menuArquivo, ui->actionImportarImagem);   // F50

    ConnectTriggered(ui->actionImportarImagem, &window, &StartMain::OnImportImage);

    ConnectTriggered(ui->actionSalvar, &window, &StartMain::OnSaveFile);
    ConnectTriggered(ui->actionSalvarComo, &window, &StartMain::OnSaveFileAs);
    ConnectTriggered(ui->actionExportarImagem, &window, &StartMain::OnExportImage);
    ConnectTriggered(ui->actionFecharAba, &window, &StartMain::OnCloseActiveTab);
    ConnectTriggered(ui->actionSair, &window, &StartMain::close);
}

void ConnectImageMenu(StartMain& window, Ui::StartMain* ui) {
    ConnectTriggered(ui->actionTamanhoDoCanvas, &window, &StartMain::OnResizeCanvas);

    // F51: girar e espelhar a folha inteira (os de Visualização giram só a vista).
    struct OrientationItem {
        const char* object_name;
        const char* text;
        CanvasOrientation op;
    };
    const OrientationItem items[] = {
        {"actionGirarCanvasHorario", QT_TRANSLATE_NOOP("MenuBuilder", "Girar Canvas 90° &Horário"), CanvasOrientation::RotateCw},
        {"actionGirarCanvasAntiHorario", QT_TRANSLATE_NOOP("MenuBuilder", "Girar Canvas 90° &Anti-horário"), CanvasOrientation::RotateCcw},
        {"actionGirarCanvas180", QT_TRANSLATE_NOOP("MenuBuilder", "Girar Canvas &180°"), CanvasOrientation::Rotate180},
        {"actionEspelharCanvasHorizontal", QT_TRANSLATE_NOOP("MenuBuilder", "Espelhar Canvas na Hori&zontal"), CanvasOrientation::FlipHorizontal},
        {"actionEspelharCanvasVertical", QT_TRANSLATE_NOOP("MenuBuilder", "Espelhar Canvas na &Vertical"), CanvasOrientation::FlipVertical},
    };
    ui->menuImagem->addSeparator();
    for (const OrientationItem& item : items) {
        QAction* action = ui->menuImagem->addAction(QCoreApplication::translate("MenuBuilder", item.text));
        action->setObjectName(QString::fromLatin1(item.object_name));
        const CanvasOrientation op = item.op;
        QObject::connect(action, &QAction::triggered, &window, [&window, op]() {
            DocumentController::ReorientCanvas(window, op);
        });
    }
}

void ConnectEditMenu(StartMain& window, Ui::StartMain* ui) {
    auto* canvas_widget = window.GetCanvasWidget();
    ConnectTriggered(ui->actionDesfazer, canvas_widget, &CanvasWidget::Undo);
    ConnectTriggered(ui->actionRefazer, canvas_widget, &CanvasWidget::Redo);

    ConnectTriggered(ui->actionRecortar, canvas_widget, &CanvasWidget::Cut);
    ConnectTriggered(ui->actionCopiar, canvas_widget, &CanvasWidget::Copy);
    ConnectTriggered(ui->actionColar, canvas_widget, &CanvasWidget::Paste);

    ConnectTriggered(ui->actionTransformacaoLivre, canvas_widget, &CanvasWidget::StartTransform);
    ConnectTriggered(ui->actionAgruparDesagrupar, window.GetLayerPanelWidget(), &LayerPanelWidget::OnGroupToggleClicked);
}

void ConnectSelectionMenu(StartMain& window, Ui::StartMain* ui) {
    auto* canvas_widget = window.GetCanvasWidget();
    if (ui->actionSelecionarTudo) {
        QObject::connect(ui->actionSelecionarTudo, &QAction::triggered, [&window]() {
            if (window.ActiveCanvas()) {
                window.GetCanvasWidget()->SelectAll();
            }
        });
    }
    if (ui->actionDesmarcar) {
        QObject::connect(ui->actionDesmarcar, &QAction::triggered, [&window]() {
            if (window.ActiveCanvas()) {
                window.GetCanvasWidget()->Deselect();
            }
        });
    }
    ConnectTriggered(ui->actionInverterSelecao, canvas_widget, &CanvasWidget::InvertSelection);
    ConnectTriggered(ui->actionPreencherSelecao, canvas_widget, &CanvasWidget::FillSelection);
    ConnectTriggered(ui->actionLimparConteudo, canvas_widget, &CanvasWidget::ClearSelection);
    if (ui->actionRecortarSelecao) {
        QObject::connect(ui->actionRecortarSelecao, &QAction::triggered, [&window]() {
            if (auto c = window.ActiveCanvas()) {
                if (c->GetSelection().HasSelection()) {
                    window.GetCanvasWidget()->CropCanvas(c->GetSelection().Bounds());
                    window.GetNavigatorWidget()->RefreshThumbnail();
                }
            }
        });
    }
}

void ConnectViewMenu(StartMain& window, Ui::StartMain* ui) {
    auto* canvas_widget = window.GetCanvasWidget();
    ConnectTriggered(ui->actionZoomIn, canvas_widget, &CanvasWidget::ZoomIn);
    ConnectTriggered(ui->actionZoomOut, canvas_widget, &CanvasWidget::ZoomOut);
    ConnectTriggered(ui->actionResetarVista, canvas_widget, &CanvasWidget::ZoomReset);
    ConnectTriggered(ui->actionEspelharHorizontal, canvas_widget, &CanvasWidget::ToggleFlip);
    ConnectTriggered(ui->actionResetarRotacao, canvas_widget, &CanvasWidget::RotateReset);
    ConnectTriggered(ui->actionGirar90Horario, canvas_widget, [canvas_widget]() {
        canvas_widget->ReorientView(CanvasOrientation::RotateCw, canvas_widget->ViewAnchor());
    });
    ConnectTriggered(ui->actionGirar90AntiHorario, canvas_widget, [canvas_widget]() {
        canvas_widget->ReorientView(CanvasOrientation::RotateCcw, canvas_widget->ViewAnchor());
    });

    // F28 — conferir valores em escala de cinza; so muda a apresentacao (I7). Os itens marcáveis
    // acompanham o estado (a vista pode mudar por outro caminho: troca de janela, X da referência).
    ConnectTriggered(ui->ActionViewGrayscale, &window, &StartMain::SetGrayscaleView);
    QObject::connect(&window, &StartMain::grayscaleViewChanged, ui->ActionViewGrayscale,
                     [act = ui->ActionViewGrayscale](bool on) { act->setChecked(on); });
    // F69 — o desenho e as referências nos mesmos quatro tons.
    QObject::connect(ui->actionVerTons, &QAction::triggered, canvas_widget, &CanvasWidget::SetTonesView);
    QObject::connect(canvas_widget, &CanvasWidget::viewportChanged, ui->actionVerTons,
                     [canvas_widget, act = ui->actionVerTons]() { act->setChecked(canvas_widget->IsTonesView()); });
    // F25 — a máscara na tela, enquanto se pinta nela.
    for (const auto& [action, view] : {std::pair{ui->actionVerMascaraVermelho, MaskView::Tint},
                                       std::pair{ui->actionVerSoMascara, MaskView::OnlyMask}}) {
        QObject::connect(action, &QAction::triggered, &window, [&window, view](bool on) { window.SetMaskView(view, on); });
        QObject::connect(&window, &StartMain::maskViewChanged, action, [action, view](MaskView changed, bool on) {
            if (changed == view) {
                action->setChecked(on);
            }
        });
    }
    // F29 — imagem de referencia flutuante (fora do documento).
    ConnectTriggered(ui->ActionReferenceWindow, &window, &StartMain::ToggleReferenceWindow);
    QObject::connect(&window, &StartMain::referenceWindowChanged, ui->ActionReferenceWindow,
                     [act = ui->ActionReferenceWindow](bool on) { act->setChecked(on); });
    // F11/F11b — destaca a aba ATIVA numa janela propria (o MESMO CanvasWidget migra entre janelas).
    ConnectTriggered(ui->actionCanvasFlutuante, &window, &StartMain::ToggleFloatingCanvas);
    QObject::connect(&window, &StartMain::floatingCanvasChanged, ui->actionCanvasFlutuante,
                     [act = ui->actionCanvasFlutuante](bool on) { act->setChecked(on); });

    // Painéis: reabrir o que foi fechado e voltar ao arranjo de fábrica.
    ui->menuVisualizacao->addSeparator();
    QMenu* panels = ui->menuVisualizacao->addMenu(QCoreApplication::translate("MenuBuilder", "&Painéis"));
    panels->setObjectName(QStringLiteral("menuPaineis"));
    if (QToolBar* icons = window.ToolIconsBar()) {
        panels->addAction(icons->toggleViewAction());
    }
    for (QDockWidget* dock : window.AllDocks()) {
        panels->addAction(dock->toggleViewAction());
    }
    panels->addSeparator();
    QAction* arrange = panels->addAction(QCoreApplication::translate("MenuBuilder", "Arrumar painéis como de fábrica"));
    arrange->setObjectName(QStringLiteral("actionArrumarPaineis"));
    QObject::connect(arrange, &QAction::triggered, &window, &StartMain::ArrangeDocksAsFactory);
}

void ConnectLayerMenu(StartMain& window, Ui::StartMain* ui) {
    auto* layer_panel = window.GetLayerPanelWidget();
    ConnectTriggered(ui->actionNovaCamada, layer_panel, &LayerPanelWidget::OnNewLayerClicked);
    ConnectTriggered(ui->actionNovoGrupo, layer_panel, &LayerPanelWidget::OnAddFolderClicked);
    ConnectTriggered(ui->actionMesclarAbaixo, layer_panel, &LayerPanelWidget::OnMergeDownClicked);
    ConnectTriggered(ui->actionMesclarVisiveis, layer_panel, &LayerPanelWidget::OnMergeVisibleClicked);
    ConnectTriggered(ui->actionAchatarImagem, layer_panel, &LayerPanelWidget::OnFlattenClicked);
    ConnectTriggered(ui->actionExcluirCamada, layer_panel, &LayerPanelWidget::OnDeleteLayerClicked);

    QObject::connect(ui->action_Altarar_a_cor_da_camada, &QAction::triggered, [&window]() {
        if (auto* panel = window.GetLayerPanelWidget()) {
            if (auto canvas = window.ActiveCanvas()) {
                if (Layer* a = canvas->ActiveLayer()) {
                    panel->OnLayerColorToggled(!a->HasLayerColor());
                }
            }
        }
    });
}

void ConnectFilterMenu(StartMain& window, Ui::StartMain* ui) {
    QObject::connect(ui->actionBrilhoContraste, &QAction::triggered, [&window]() {
        RunLayerFilterDialog<BrightnessContrastDialog>(window);
    });
    QObject::connect(ui->actionMatizSaturacao, &QAction::triggered, [&window]() {
        RunLayerFilterDialog<HueSaturationDialog>(window);
    });
    QObject::connect(ui->actionDesfoqueGaussiano, &QAction::triggered, [&window]() {
        RunLayerFilterDialog<GaussianBlurDialog>(window);
    });
}

void ConnectAboutAndQuickBar(StartMain& window, Ui::StartMain* ui) {
    // F9a: "Preferências..." no fim do menu Editar (a acao vive no .ui: texto, Ctrl+, e menuRole).
    if (ui->actionPreferencias) {
        QObject::connect(ui->actionPreferencias, &QAction::triggered, [&window]() {
            PreferencesDialog::Show(window);
        });
    }
    QObject::connect(ui->actionBoasVindas, &QAction::triggered, [&window]() { Welcome::ShowAgain(window); });
    if (ui->actionSobre_o_Programa) {
        QObject::connect(ui->actionSobre_o_Programa, &QAction::triggered, [&window]() {
            AboutDialog::ShowProgramAbout(&window);
        });
    }
    if (ui->actionSobre_a_Sumi) {
        QObject::connect(ui->actionSobre_a_Sumi, &QAction::triggered, [&window]() {
            AboutDialog::ShowSumiAbout(&window);
        });
    }
    if (ui->actionCreditos) {
        QObject::connect(ui->actionCreditos, &QAction::triggered, [&window]() {
            AboutDialog::ShowCredits(&window);
        });
    }
    QObject::connect(ui->actionVerLogs, &QAction::triggered, [&window]() {
        auto* dlg = new LogViewerDialog(&window);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->show();
    });
}

// F12: todas as acoes de menu vivem no .ui (algumas com a tecla de fabrica no XML); a partir daqui
// quem manda e o registry (padrao identico ao .ui), para a dica do menu nunca divergir do teclado.
void BindUiShortcuts(StartMain& window, Ui::StartMain* ui) {
    const std::pair<QAction*, ShortcutAction> bindings[] = {
        {ui->actionNovo, ShortcutAction::FileNew},
        {ui->actionAbrir, ShortcutAction::FileOpen},
        {ui->actionImportarImagem, ShortcutAction::FileImport},
        {ui->actionSalvar, ShortcutAction::FileSave},
        {ui->actionSalvarComo, ShortcutAction::FileSaveAs},
        {ui->actionExportarImagem, ShortcutAction::FileExport},
        {ui->actionFecharAba, ShortcutAction::FileCloseTab},
        {ui->actionSair, ShortcutAction::FileQuit},
        {ui->actionDesfazer, ShortcutAction::EditUndo},
        {ui->actionRefazer, ShortcutAction::EditRedo},
        {ui->actionRecortar, ShortcutAction::EditCut},
        {ui->actionCopiar, ShortcutAction::EditCopy},
        {ui->actionColar, ShortcutAction::EditPaste},
        {ui->actionTransformacaoLivre, ShortcutAction::EditTransform},
        {ui->actionAgruparDesagrupar, ShortcutAction::EditGroup},
        {ui->actionSelecionarTudo, ShortcutAction::SelectAll},
        {ui->actionDesmarcar, ShortcutAction::SelectDeselect},
        {ui->actionInverterSelecao, ShortcutAction::SelectInvert},
        {ui->actionPreencherSelecao, ShortcutAction::SelectFill},
        {ui->actionLimparConteudo, ShortcutAction::SelectClear},
        {ui->actionRecortarSelecao, ShortcutAction::SelectCrop},
        {ui->actionZoomIn, ShortcutAction::ViewZoomIn},
        {ui->actionZoomOut, ShortcutAction::ViewZoomOut},
        {ui->actionResetarVista, ShortcutAction::ViewReset},
        {ui->actionEspelharHorizontal, ShortcutAction::ViewFlip},
        {ui->actionResetarRotacao, ShortcutAction::ViewResetRotation},
        {ui->actionGirar90Horario, ShortcutAction::ViewRotateCw},
        {ui->actionGirar90AntiHorario, ShortcutAction::ViewRotateCcw},
        {ui->ActionViewGrayscale, ShortcutAction::ViewGrayscale},
        {ui->actionVerMascaraVermelho, ShortcutAction::ViewMaskTint},
        {ui->actionVerSoMascara, ShortcutAction::ViewMaskOnly},
        {ui->actionMostrarReguas, ShortcutAction::ViewRulers},
        {ui->actionMostrarGuias, ShortcutAction::ViewSheetGuides},
        {ui->actionCanvasFlutuante, ShortcutAction::ViewFloatingCanvas},
        {ui->actionNovaCamada, ShortcutAction::LayerNew},
        {ui->actionNovoGrupo, ShortcutAction::LayerNewGroup},
        {ui->actionMesclarAbaixo, ShortcutAction::LayerMergeDown},
        {ui->actionMesclarVisiveis, ShortcutAction::LayerMergeVisible},
        {ui->actionAchatarImagem, ShortcutAction::LayerFlatten},
        {ui->actionExcluirCamada, ShortcutAction::LayerDelete},
        {ui->action_Altarar_a_cor_da_camada, ShortcutAction::LayerColor},
        {ui->actionPreferencias, ShortcutAction::AppPreferences},
        {ui->actionBrilhoContraste, ShortcutAction::FilterBrightnessContrast},
        {ui->actionMatizSaturacao, ShortcutAction::FilterHueSaturation},
        {ui->actionDesfoqueGaussiano, ShortcutAction::FilterGaussianBlur},
        {ui->actionVerLogs, ShortcutAction::AppLogs},
    };
    for (const auto& [qaction, action] : bindings) {
        window.BindMenuShortcut(action, qaction);
    }
}

} // namespace

void MenuBuilder::BuildMenus(StartMain& window) {
    auto* ui = window.ui;
    if (!ui) {
        return;
    }

    ConnectFileMenu(window, ui);
    ConnectImageMenu(window, ui);
    ConnectEditMenu(window, ui);
    ConnectSelectionMenu(window, ui);
    ConnectViewMenu(window, ui);
    SheetGuidesMenu::Install(window, *ui);   // F41h/F41i
    ConnectLayerMenu(window, ui);
    ConnectFilterMenu(window, ui);
    // Draw Coop (F14/C1): menu "Conexão" antes de "Ajuda".
    CoopController::Install(window, ui->menuSobre ? ui->menuSobre->menuAction() : nullptr);
    ConnectAboutAndQuickBar(window, ui);
    BindUiShortcuts(window, ui);
    InstallMenuIcons(*window.menuBar());
    for (const QAction* top : window.menuBar()->actions()) {
        if (QMenu* menu = top->menu()) {
            FinishMenu(*menu);
        }
    }
}

} // namespace Draw
