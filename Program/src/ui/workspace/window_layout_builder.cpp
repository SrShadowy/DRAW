#include "window_layout_builder.hpp"
#include "../canvas/floating_canvas_host.hpp"
#include "../canvas/floating_canvas_controller.hpp"
#include "../canvas/canvas_selection_handler.hpp"
#include "../canvas/canvas_snapshot_view.hpp"
#include "../color/color_palette_widget.hpp"
#include "../color/recent_color_tracker.hpp"
#include "../common/ui_icons.hpp"
#include "../document/doc_tab_bar.hpp"
#include "../document/history_panel_widget.hpp"
#include "../main_window/startmain.h"
#include "ui_startmain.h"
#include "../common/ui_text.hpp"
#include <QCoreApplication>
#include <QDockWidget>
#include <QTabWidget>
#include <QStatusBar>
#include <QPushButton>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QScreen>
#include <QGuiApplication>
#include <QLabel>
#include <QAction>
#include <QKeySequence>
#include <algorithm>
#include <array>
#include <utility>

namespace Draw {

void WindowLayoutBuilder::SetupCentralLayout(StartMain& window) {
    // O centro vem do startmain.ui (QuickBar com rolagem, abas, slot do canvas com aviso e retrato).
    // Aqui só entra o que depende de estado: o CanvasWidget, a primeira aba e as conexões.
    Ui::StartMain* ui = window.ui;
    window.quick_bar_widget_ = ui->quickBar;
    ui->QuickBarScrollArea->setFixedHeight(window.quick_bar_widget_->height());

    window.doc_tabs_ = ui->DocTabBar;
    if (!window.docs_.empty()) {
        window.doc_tabs_->addTab(window.docs_[0].title);
    }
    QObject::connect(ui->DocTabBar, &DocTabBar::floatRequested, &window,
                     [&window](int index) { window.FloatDocument(index); });

    window.canvas_slot_ = ui->canvasSlot;
    //window.canvas_slot_ = ui->canvasSlotLayout;
    window.canvas_placeholder_ = ui->CanvasFloatingPlaceholder;
    window.canvas_placeholder_->hide();
    // F11b: com o canvas vivo numa janela flutuante, a area central mostra o retrato da aba
    // encaixada; clicar nele traz o canvas de volta para ca.
    window.canvas_main_snapshot_ = ui->CanvasSnapshotView;
    window.canvas_main_snapshot_->hide();
    QObject::connect(window.canvas_main_snapshot_, &CanvasSnapshotView::clicked, &window,
                     [&window]() { FloatingCanvasController::ActivateMainArea(window); });
    ui->canvasSlotLayout->addWidget(window.canvas_widget_, 1);
    window.empty_document_label_ = new QLabel(
        UiText::tr("Nenhum documento aberto.\nUse Novo Canvas (Ctrl+N) ou Abrir (Ctrl+O)."),
        window.canvas_slot_);
    window.empty_document_label_->setObjectName(QStringLiteral("emptyDocumentLabel"));
    window.empty_document_label_->setAlignment(Qt::AlignCenter);
    window.empty_document_label_->setWordWrap(true);
    window.empty_document_label_->hide();
    ui->canvasSlotLayout->addWidget(window.empty_document_label_, 1);

    QObject::connect(window.doc_tabs_, &QTabBar::currentChanged, &window, &StartMain::OnTabChanged);
    QObject::connect(window.doc_tabs_, &QTabBar::tabCloseRequested, &window, &StartMain::OnTabCloseRequested);
    FloatingCanvasHost::InstallTabTearOff(window.doc_tabs_, &window);
    QObject::connect(window.quick_bar_widget_, &QuickBarWidget::stabilizerChanged, &window, &StartMain::OnStabilizerChanged);
}

void WindowLayoutBuilder::SetupDocks(StartMain& window) {
    // Os quatro docks (nomes do saveState, títulos, áreas e ordem) vêm do startmain.ui. Aqui entram os
    // cantos e os painéis que recebem estado no construtor (paleta e camadas).
    window.setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
    window.setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    window.setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);
    window.setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);

    Ui::StartMain* ui = window.ui;
    window.tool_panel_widget_ = ui->toolPanel;
    window.tool_panel_widget_->setMinimumWidth(kToolPanelMinWidth);
    window.dock_tool_ = ui->DockTool;
    SetupBrushPartDocks(window);

    window.scratchpad_widget_ = ui->scratchpad;
    window.dock_scratchpad_ = ui->DockScratchpad;

    window.color_tabs_ = ui->colorTabs;
    window.color_wheel_widget_ = ui->colorWheel;
    window.color_sliders_widget_ = ui->colorSliders;
    window.navigator_widget_ = ui->navigator;
    // F30: amostras de cores recentes e da paleta extraida, nao fazem parte do documento.
    window.color_palette_widget_ = new ColorPaletteWidget(window.settings_store_, window.color_tabs_);
    window.recent_color_tracker_ = new RecentColorTracker(window.settings_store_, &window);
    window.dock_color_ = ui->DockColor;
    SetupRecentColorsDock(window);

    window.layer_panel_widget_ = new LayerPanelWidget(window.canvas_, &window);
    window.layer_panel_widget_->SetHistoryManager(&window.canvas_widget_->History());
    // F39a: mover e transformar alcançam as camadas selecionadas no painel.
    CanvasSelectionHandler::SetLayerSelectionProvider(*window.canvas_widget_, [panel = window.layer_panel_widget_]() {
        return panel->SelectionState().SelectedIds();
    });
    window.dock_layer_ = ui->DockLayer;
    window.dock_layer_->setWidget(window.layer_panel_widget_);
    // Histórico: nasce fechado (a barra de abas tiraria altura da coluna em tela de 768) e abre
    // pelo menu Painéis em aba com Camadas, já na frente. O grupo de abas só existe depois de
    // aberto: com uma aba escondida nele, o Qt muda as colunas em 1 px a cada TAB (modo imersivo).
    window.history_panel_widget_ = new HistoryPanelWidget(*window.canvas_widget_, &window);
    window.dock_history_ = ui->DockHistory;
    window.dock_history_->setWidget(window.history_panel_widget_);
    window.dock_history_->hide();
    QObject::connect(window.dock_history_->toggleViewAction(), &QAction::triggered, &window,
                     [&window](bool shown) {
                         QDockWidget* history = window.dock_history_;
                         if (!shown) {
                             return;
                         }
                         const bool beside_layers = !history->isFloating() && !window.dock_layer_->isFloating() &&
                             window.dockWidgetArea(history) == window.dockWidgetArea(window.dock_layer_);
                         if (beside_layers && window.tabifiedDockWidgets(history).isEmpty()) {
                             window.tabifyDockWidget(window.dock_layer_, history);
                         }
                         history->raise();
                     });
    window.dock_room_ = ui->DockRoom;   // abre sozinho ao entrar numa sala
    window.dock_room_->hide();
    // Arranjo de fábrica (os painéis como o startmain.ui os empilha): "Arrumar painéis" volta a ele.
    // No 1º show ele é fotografado de novo, já com as alturas de ApplyFactoryDockHeights.
    window.factory_dock_state_ = window.saveState();
}

void WindowLayoutBuilder::SetupRecentColorsDock(StartMain& window) {
    window.dock_recent_colors_ = window.ui->DockRecentColors;
    window.dock_recent_colors_->hide();
    PlaceRecentColors(window);
    // O painel mostra ou esconde por vários caminhos (menu, ×, botão da aba, layout salvo, TAB): a
    // ação dele acompanha todos. Pelo menu ela muda ANTES de o painel mudar (o Qt só o mostra ou fecha
    // no `triggered`), por isso os dois avisos.
    QAction* action = window.dock_recent_colors_->toggleViewAction();
    QObject::connect(action, &QAction::toggled, &window, [&window](bool) { PlaceRecentColors(window); });
    QObject::connect(action, &QAction::triggered, &window, [&window](bool) {
        PlaceRecentColors(window);
        GiveRecentColorsRoom(window);
    });
}

void WindowLayoutBuilder::GiveRecentColorsRoom(StartMain& window) {
    QDockWidget* dock = window.dock_recent_colors_;
    // Aberto agora e encaixado: o Qt dá a altura mínima, que mal mostra uma linha de amostras.
    if (!dock->isHidden() && !dock->isFloating() && dock->height() < kRecentColorsDockHeight) {
        window.resizeDocks({dock}, {kRecentColorsDockHeight}, Qt::Vertical);
    }
}

void WindowLayoutBuilder::PlaceRecentColors(StartMain& window) {
    QDockWidget* dock = window.dock_recent_colors_;
    QTabWidget* tabs = window.color_tabs_;
    ColorPaletteWidget* palette = window.color_palette_widget_;
    const int tab = tabs->indexOf(palette);
    if (!dock->isHidden()) {
        if (tab >= 0) {
            tabs->removeTab(tab);
        }
        dock->setWidget(palette);
        palette->show();
        return;
    }
    if (tab >= 0) {
        return;
    }
    dock->setWidget(nullptr);
    const int index = tabs->addTab(palette, UiText::tr("Recentes"));
    QToolButton* detach = FloatingCanvasHost::MakeTitleButton(
        UiIcons::Detach(kTabIconSize), UiText::tr("Tirar daqui: vira um painel que se move"), tabs->tabBar());
    detach->setObjectName(QStringLiteral("RecentColorsDetachButton"));
    QObject::connect(detach, &QToolButton::clicked, dock, [&window, dock]() {
        dock->show();
        window.color_tabs_->setCurrentIndex(0);   // a roda, que se usa junto das recentes
        GiveRecentColorsRoom(window);
    });
    tabs->tabBar()->setTabButton(index, QTabBar::RightSide, detach);
}

void WindowLayoutBuilder::ApplyFactoryDockHeights(StartMain& window) {
    // O Qt reparte a coluna por igual, sem olhar o que cada painel pede. Aqui Ferramentas,
    // Estabilizador e Básico recebem a altura do próprio conteúdo, nessa ordem, e o Mais fica com o
    // resto (rola por dentro). O Rascunho mantém a altura dele.
    QList<QDockWidget*> docks{window.dock_tool_};
    docks.append(QList<QDockWidget*>(window.dock_brush_parts_.begin(), window.dock_brush_parts_.end()));
    int available = 0;
    for (QDockWidget* dock : docks) {
        if (window.dockWidgetArea(dock) != Qt::LeftDockWidgetArea || dock->isFloating() || !dock->isVisible()) {
            return;   // arranjo diferente do de fábrica: não mexe
        }
        available += dock->height();
    }
    QList<int> heights;
    for (qsizetype i = 0; i < docks.size(); ++i) {
        const bool last = (i + 1 == docks.size());
        int reserved_after = 0;
        for (qsizetype j = i + 1; j < docks.size(); ++j) {
            reserved_after += docks[j]->minimumSizeHint().height();
        }
        const int height = last ? available
                                : std::max(docks[i]->minimumSizeHint().height(),
                                           std::min(docks[i]->sizeHint().height(), available - reserved_after));
        heights << height;
        available -= height;
    }
    window.resizeDocks(docks, heights, Qt::Vertical);
    window.factory_dock_state_ = window.saveState();
}

void WindowLayoutBuilder::SetupBrushPartDocks(StartMain& window) {
    // Painéis empilhados, lado a lado ou em abas, como o usuário quiser (o Qt só aceita lado a lado
    // dentro da mesma área com AllowNestedDocks).
    window.setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowNestedDocks |
                          QMainWindow::AllowTabbedDocks);
    // Abas de painéis agrupados em cima, como nas abas de documento (o padrão do Qt é embaixo).
    window.setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);
    Ui::StartMain* ui = window.ui;
    // Ícones das ferramentas numa barra vertical da altura da janela (como era dentro do painel),
    // fora da coluna de painéis: assim eles não disputam altura com as partes do pincel.
    window.tool_bar_ = new QToolBar(QCoreApplication::translate("WindowLayoutBuilder", "Ícones das ferramentas"), &window);
    window.tool_bar_->setObjectName(QStringLiteral("ToolBarTools"));
    window.tool_bar_->setAllowedAreas(Qt::LeftToolBarArea | Qt::RightToolBarArea);
    window.tool_bar_->setOrientation(Qt::Vertical);
    window.tool_bar_->addWidget(window.tool_panel_widget_->DetachToolStrip());
    window.addToolBar(Qt::LeftToolBarArea, window.tool_bar_);

    const std::array<std::pair<ToolPanelPart, QDockWidget*>, kToolPanelPartCount> parts{{
        {ToolPanelPart::Stabilizer, ui->DockBrushStabilizer},
        {ToolPanelPart::Basic, ui->DockBrushBasic},
        {ToolPanelPart::More, ui->DockBrushMore},
    }};
    for (const auto& [part, dock] : parts) {
        dock->setWidget(window.tool_panel_widget_->DetachPart(part));
        window.dock_brush_parts_[static_cast<size_t>(part)] = dock;
    }
}

void WindowLayoutBuilder::SetupStatusBar(StartMain& window) {
    window.status_dim_label_ = new QLabel(
        QString("%1 × %2 px").arg(kDefaultCanvasWidth).arg(kDefaultCanvasHeight),
        &window);
    // Os textos mudam enquanto se desenha. Sem isto eles entram na largura mínima da janela: pequena, ela
    // crescia no meio do traço e o canvas andava debaixo da caneta.
    window.statusBar()->setSizePolicy(QSizePolicy::Ignored, window.statusBar()->sizePolicy().verticalPolicy());
    window.status_mem_label_ = new QLabel("RAM: 0 KB", &window);
    window.status_pos_label_ = new QLabel("X: 0, Y: 0", &window);
    window.status_pres_label_ = new QLabel("Pres: 0%", &window);
    window.status_zoom_label_ = new QLabel("100%", &window);

    window.status_zoom_slider_ = new QSlider(Qt::Horizontal, &window);
    window.status_zoom_slider_->setRange(kZoomSliderMinPercent, kZoomSliderMaxPercent);
    window.status_zoom_slider_->setValue(kZoomSliderDefaultPercent);
    window.status_zoom_slider_->setFixedWidth(kZoomSliderWidth);
    window.status_zoom_slider_->setToolTip("Zoom");

    QObject::connect(window.status_zoom_slider_, &QSlider::valueChanged, &window, [&window](int v) {
        window.canvas_widget_->SetZoom(v / kPercentScale);
    });

    auto* btn_fit = new QPushButton("[ ]", &window);
    btn_fit->setFixedSize(kFitButtonWidth, kFitButtonHeight);
    btn_fit->setToolTip(UiText::tr("Ajustar à Tela (100%)"));

    QObject::connect(btn_fit, &QPushButton::clicked, window.canvas_widget_, &CanvasWidget::ZoomReset);

    window.statusBar()->addWidget(window.status_dim_label_);
    window.statusBar()->addPermanentWidget(window.status_mem_label_);
    window.statusBar()->addPermanentWidget(window.status_pos_label_);
    window.statusBar()->addPermanentWidget(window.status_pres_label_);
    window.statusBar()->addPermanentWidget(window.status_zoom_label_);
    window.statusBar()->addPermanentWidget(window.status_zoom_slider_);
    window.statusBar()->addPermanentWidget(btn_fit);
    UpdateMemoryStatus(window);
}

void WindowLayoutBuilder::UpdateMemoryStatus(StartMain& window) {
    if (!window.status_mem_label_ || !window.canvas_) {
        return;
    }
    const size_t pixel_bytes = window.canvas_->TotalMemoryBytes();
    size_t active_tiles = 0;
    for (size_t i = 0; i < window.canvas_->LayerCount(); ++i) {
        if (const Layer* lay = window.canvas_->GetLayer(i)) {
            active_tiles += lay->Grid().ActiveTileCount();
            if (lay->HasMask()) {
                active_tiles += lay->MaskGrid().ActiveTileCount();
            }
        }
    }
    constexpr double kKb = 1024.0;
    constexpr double kMb = 1024.0 * 1024.0;
    QString text;
    if (pixel_bytes >= 1024ULL * 1024ULL) {
        text = QString("RAM: %1 MB").arg(static_cast<double>(pixel_bytes) / kMb, 0, 'f', 1);
    } else {
        text = QString("RAM: %1 KB").arg(static_cast<double>(pixel_bytes) / kKb, 0, 'f', 0);
    }
    window.status_mem_label_->setText(text);

    size_t hist_bytes = 0;
    size_t hist_max = 0;
    if (window.canvas_widget_) {
        hist_bytes = window.canvas_widget_->History().CurrentMemoryBytes();
        hist_max = window.canvas_widget_->History().MaxMemoryBytes();
    }
    window.status_mem_label_->setToolTip(
        UiText::tr("Pixels ativos: %1 MB (%2 tiles)\nHistórico Undo/Redo: %3 / %4 MB")
            .arg(static_cast<double>(pixel_bytes) / kMb, 0, 'f', 2)
            .arg(active_tiles)
            .arg(static_cast<double>(hist_bytes) / kMb, 0, 'f', 2)
            .arg(static_cast<double>(hist_max) / kMb, 0, 'f', 0));
}

} // namespace Draw
