// StartMain — janela principal: monta a janela, trata os eventos do Qt e repassa cores, pincel e vista.
// O resto da classe mora em arquivos por assunto (mesma classe, só os corpos separados):
//   startmain_wiring.cpp      ligação dos sinais (construtor)
//   startmain_documents.cpp   abas, título, "modificado", autosave, atalhos de arquivo
//   startmain_emergency.cpp   sessão do sistema encerrando e falta de memória
//   startmain_settings.cpp    estado inicial, preferências, perfis de layout, atalhos, histórico
//   startmain_view_modes.cpp  canvas flutuante, preto e branco, referência, modo imersivo
#include "startmain.h"
#include "../references/reference_desk.hpp"
#include "../canvas/canvas_stroke_handler.hpp"
#include "../color/recent_color_tracker.hpp"
#include "ui_startmain.h"
#include "../theme/app_palette.hpp"
#include "../theme/theme.hpp"
#include "../workspace/window_layout_builder.hpp"
#include "../document/document_controller.hpp"
#include "../canvas/canvas_drop_handler.hpp"
#include "../workspace/workspace_profiles_ui.hpp"
#include "../document/untitled_title.hpp"
#include <QAction>
#include <QMenu>
#include <QTimer>
#include <cmath>
#include <algorithm>

StartMain::StartMain(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::StartMain) {
    ui->setupUi(this);
    setWindowTitle("DRAW");

    // F9a: preferencias antes de qualquer consumidor (o CoopController le apelido/endereco na
    // construcao, dentro de ConnectUiActions) e antes de decidir o documento da abertura.
    settings_store_.Initialize();
    const Draw::StartupOpenMode startup = settings_store_.Settings().startup.open;
    if (startup == Draw::StartupOpenMode::DefaultCanvas) {
        canvas_ = std::make_shared<Draw::Canvas>(
            Draw::WindowLayoutBuilder::kDefaultCanvasWidth,
            Draw::WindowLayoutBuilder::kDefaultCanvasHeight,
            Draw::WindowLayoutBuilder::kDefaultCanvasDpi);
        canvas_->SetModified(false);
        docs_.push_back({canvas_, Draw::UntitledTitle(1), "", false});
    }
    canvas_widget_ = new Draw::CanvasWidget(canvas_, brush_engine_, renderer_, this);
    if (canvas_) {
        canvas_widget_->SetCanvas(canvas_, docs_[0].history);
    }

    setAcceptDrops(true);
    Draw::WindowLayoutBuilder::SetupCentralLayout(*this);
    SetupDockWidgets();
    SetupStatusBar();
    ConnectUiActions();
    ApplySaiStyleSheet();
    if (!docs_.empty()) {
        UpdateDocTitle(0);
    }
    InitializeDefaultStateAndPersistence();
    UpdateEmptyDocumentState();
    if (startup == Draw::StartupOpenMode::NewCanvasDialog || startup == Draw::StartupOpenMode::LastWork) {
        QTimer::singleShot(0, this, &StartMain::RunStartupDocumentAction);
    }
    ConnectSessionEnd();
}

StartMain::~StartMain() {
    Draw::WorkspaceProfilesUi::Uninstall(*this);
    Draw::WindowLayoutBuilder::DisconnectLayoutPersistence(*this);
    delete ui;
}

void StartMain::closeEvent(QCloseEvent* event) {
    if (session_over_) {
        QMainWindow::closeEvent(event);   // as cópias de recuperação ficam para a próxima abertura
        return;
    }
    if (canvas_widget_) {
        Draw::CanvasStrokeHandler::SettleAllStrokes(*canvas_widget_);
    }
    if (!Draw::DocumentController::PromptSaveAllModified(*this)) {
        event->ignore();
        return;
    }
    autosave_manager_.OnCleanShutdown();
    if (reference_desk_) {
        reference_desk_->CloseAll();   // as soltas de um desenho sem arquivo voltam para o quadro
    }
    layout_store_.SaveLayoutNow(Draw::WindowLayoutBuilder::CaptureSnapshot(*this));
    layout_store_.FlushAll();
    QMainWindow::closeEvent(event);
}

bool StartMain::eventFilter(QObject* watched, QEvent* event) {
    if (!is_restoring_layout_ && event &&
        (event->type() == QEvent::Resize || event->type() == QEvent::Move)) {
        const auto docks = AllDocks();
        if (std::find(docks.begin(), docks.end(), watched) != docks.end()) {
            layout_store_.ScheduleSave();
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void StartMain::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    if (!is_restoring_layout_) {
        layout_store_.ScheduleSave();
    }
}

void StartMain::moveEvent(QMoveEvent* event) {
    QMainWindow::moveEvent(event);
    if (!is_restoring_layout_) {
        layout_store_.ScheduleSave();
    }
}

void StartMain::dragEnterEvent(QDragEnterEvent* event) {
    if (Draw::CanvasDropHandler::CanAccept(event->mimeData())) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void StartMain::dropEvent(QDropEvent* event) {
    Draw::CanvasDropHandler::HandleDropOutside(*this, event);
}

void StartMain::SetupDockWidgets() {
    Draw::WindowLayoutBuilder::SetupDocks(*this);
}

void StartMain::SetupStatusBar() {
    Draw::WindowLayoutBuilder::SetupStatusBar(*this);
}

void StartMain::OnColorChanged(Draw::Color32 color) {
    color_wheel_widget_->SetColor(color);
    color_sliders_widget_->SetColor(color);
    brush_engine_.SetActiveColor(color);
    scratchpad_widget_->SetActiveColor(color);
    canvas_widget_->SetSecondaryColor(color_wheel_widget_->SecondaryColor());
    tool_panel_widget_->SetColors(color, color_wheel_widget_->SecondaryColor(), color_wheel_widget_->IsTransparentActive());
    if (!is_restoring_layout_) {
        layout_store_.ScheduleSave();
    }
}

void StartMain::OnColorAdjusted(Draw::Color32 color) {
    OnColorChanged(color);
    recent_color_tracker_->Adjust(color);
}

void StartMain::OnUserColorPicked(Draw::Color32 color) {
    OnColorChanged(color);
    recent_color_tracker_->Pick(color);
}

void StartMain::OnBrushParamsChanged(const Draw::BrushParams& params) {
    brush_engine_.SetParams(params);
}

void StartMain::OnStabilizerChanged(int level) {
    brush_engine_.SetStabilizerLevel(level);
    quick_bar_widget_->SetStabilizerLevel(level);
    tool_panel_widget_->SetStabilizerLevel(level);
    if (!is_restoring_layout_) {
        layout_store_.ScheduleSave();
    }
}

void StartMain::OnCursorMoved(int x, int y, float pressure) {
    if (status_pos_label_) {
        status_pos_label_->setText(QString("X: %1, Y: %2").arg(x).arg(y));
    }
    if (status_pres_label_) {
        status_pres_label_->setText(
            QString("Pres: %1%").arg(static_cast<int>(pressure * Draw::WindowLayoutBuilder::kPercentScale)));
    }
}

void StartMain::OnViewportChanged(float zoom, float rotation, const QPointF& center, const QSizeF& view_size, bool flipped) {
    navigator_widget_->UpdateViewport(zoom, rotation, center, view_size, flipped);
    quick_bar_widget_->SetZoom(zoom);
    quick_bar_widget_->SetRotation(rotation);
    quick_bar_widget_->SetFlipped(flipped);

    const int zoom_percent = static_cast<int>(std::round(zoom * Draw::WindowLayoutBuilder::kPercentScale));
    if (status_zoom_label_) {
        status_zoom_label_->setText(QString("%1%").arg(zoom_percent));
    }
    if (status_zoom_slider_) {
        status_zoom_slider_->blockSignals(true);
        status_zoom_slider_->setValue(zoom_percent);
        status_zoom_slider_->blockSignals(false);
    }
}

void StartMain::UpdateEmptyDocumentState() {
    const bool empty = docs_.empty();
    if (canvas_widget_) {
        canvas_widget_->setVisible(!empty);
    }
    if (empty_document_label_) {
        empty_document_label_->setVisible(empty);
    }
    if (layer_panel_widget_) {
        layer_panel_widget_->setEnabled(!empty);
    }
    const auto set_document_actions = [empty](std::initializer_list<QAction*> actions) {
        for (QAction* action : actions) {
            if (action) {
                action->setEnabled(!empty);
            }
        }
    };
    set_document_actions({ui->actionSalvar, ui->actionSalvarComo, ui->actionExportarImagem,
                          ui->actionFecharAba, ui->actionDesfazer, ui->actionRefazer,
                          ui->actionRecortar, ui->actionCopiar, ui->actionColar,
                          ui->actionTransformacaoLivre, ui->actionAgruparDesagrupar,
                          ui->actionSelecionarTudo, ui->actionDesmarcar, ui->actionInverterSelecao,
                          ui->actionPreencherSelecao, ui->actionLimparConteudo, ui->actionRecortarSelecao,
                          ui->actionNovaCamada, ui->actionNovoGrupo, ui->actionMesclarAbaixo,
                          ui->actionMesclarVisiveis, ui->actionAchatarImagem,
                          ui->action_Altarar_a_cor_da_camada, ui->actionExcluirCamada,
                          ui->actionTamanhoDoCanvas, ui->actionBrilhoContraste, ui->actionMatizSaturacao,
                          ui->actionDesfoqueGaussiano, ui->actionZoomIn, ui->actionZoomOut,
                          ui->actionResetarVista, ui->actionEspelharHorizontal, ui->actionResetarRotacao,
                          ui->actionGirar90Horario, ui->actionGirar90AntiHorario, ui->ActionViewGrayscale,
                          ui->actionVerMascaraVermelho, ui->actionVerSoMascara, ui->actionCanvasFlutuante});
    for (QMenu* menu : {ui->menuSelecao, ui->menuCamadas, ui->menuImagem, ui->menuOpc_e, ui->menuReguasGuias}) {
        if (menu) {
            menu->setEnabled(!empty);
        }
    }
    for (QAction* action : ui->menuImagem->actions()) {
        if (!action->isSeparator()) {
            action->setEnabled(!empty);
        }
    }
    if (status_dim_label_) {
        if (empty) {
            status_dim_label_->setText(QStringLiteral("—"));
        } else if (canvas_) {
            status_dim_label_->setText(QString("%1 × %2 px").arg(canvas_->Width()).arg(canvas_->Height()));
        }
    }
}

void StartMain::ApplySaiStyleSheet() {
    Draw::AppPalette::ApplyToApplication(Draw::Theme::Active());
    Draw::Theme::Apply(this);
}
