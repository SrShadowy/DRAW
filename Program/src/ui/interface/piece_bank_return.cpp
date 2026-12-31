// A volta: cada peça emprestada pelo banco de novo no lugar dela na janela de painéis encaixados. É o
// construtor de piece_bank.cpp ao contrário; o que mudar lá muda aqui.
#include "piece_bank.hpp"

#include "../color/color_palette_widget.hpp"
#include "../color/color_sliders_widget.hpp"
#include "../color/color_wheel_widget.hpp"
#include "../color/recent_color_strip.hpp"
#include "../common/segmented_tabs.hpp"
#include "../layers/layer_panel_widget.hpp"
#include "../main_window/startmain.h"
#include "../theme/project/workspace_widgets_theme.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "../tool_panels/tool_strip_widget.hpp"
#include "../workspace/window_layout_builder.hpp"
#include "dock_pieces.hpp"
#include <QDockWidget>
#include <QMenuBar>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QToolBar>
#include <QVBoxLayout>

namespace Draw::Zones {

void PieceBank::GiveBack(QWidget& leaving) {
    pieces_changed_.stop();
    pieces_changed_.disconnect();
    LeaveCleanPanels();
    ReturnColorTabs();
    ReturnDocks();
    ReturnFrameBars();
    ReturnCenter();
    parking_->setParent(&leaving);
    setParent(&leaving);
}

void PieceBank::LeaveCleanPanels() {
    ToolPanelWidget& panel = *window_.GetToolPanelWidget();
    panel.LeaveCleanLook();
    panel.GetToolStrip()->SetShortcutHost(*panel.GetToolStrip());
    window_.GetLayerPanelWidget()->LeaveCleanLook();
    if (auto* models = window_.findChild<ColorSlidersWidget*>()->findChild<QTabWidget*>()) {
        LeaveSegmentedTabs(*models, []() { return ThemeProject::WorkspaceWidgetsTheme::ColorSlidersTabsStyle(); });
        models->setTabText(models->count() - 1, gray_title_);
    }
    if (recent_colors_) {
        recent_colors_->SetSwatchSize(ColorPaletteWidget::kDefaultSwatchPx);
        delete window_.GetColorWheelWidget()->parentWidget()->findChild<RecentColorStrip*>();
    }
}

// Roda, Navegador, Recentes. A última sai para o PlaceRecentColors a pôr de novo, com o botão de soltar.
void PieceBank::ReturnColorTabs() {
    if (!color_tabs_) {
        return;
    }
    for (QWidget* page : {navigator_, static_cast<QWidget*>(recent_colors_)}) {
        if (const int tab = color_tabs_->indexOf(page); tab >= 0) {
            color_tabs_->removeTab(tab);
            Park(page);
        }
    }
    if (navigator_) {
        color_tabs_->addTab(navigator_, navigator_title_);
    }
    if (recent_colors_) {
        WindowLayoutBuilder::PlaceRecentColors(window_);
    }
    color_tabs_->setTabBarAutoHide(false);
    LeaveSegmentedTabs(*color_tabs_, []() { return QString(); });
}

// Só o conteúdo; quem põe os painéis na janela e lhes dá tamanho é o StartMain::TakeDockLayoutBack.
void PieceBank::ReturnDocks() {
    for (const DockPiece& entry : kDockPieces) {
        auto* dock = window_.findChild<QDockWidget*>(QLatin1String(entry.dock));
        if (!dock) {
            continue;
        }
        dock->removeEventFilter(this);
        QWidget* content = pieces_.value(QLatin1String(entry.piece));
        if (content && content != recent_colors_) {
            dock->setWidget(content);
            content->show();
        }
    }
    dock_pieces_.clear();
    if (QToolBar* tools = window_.ToolIconsBar()) {
        window_.addToolBar(Qt::LeftToolBarArea, tools);
    }
}

// O setMenuBar e o setStatusBar apagam as de reserva, e com elas o repasse dos avisos.
void PieceBank::ReturnFrameBars() {
    menu_bar_->setNativeMenuBar(native_menu_bar_);
    window_.setMenuBar(menu_bar_);
    auto* status = static_cast<QStatusBar*>(pieces_.value(QStringLiteral("status")));
    status->setSizeGripEnabled(true);
    window_.setStatusBar(status);
}

void PieceBank::ReturnCenter() {
    if (!old_center_) {
        return;
    }
    auto* tabs = static_cast<QTabBar*>(pieces_.value(QStringLiteral("abas")));
    tabs->setSizePolicy(tabs_policy_);
    tabs->setExpanding(tabs_expanding_);
    tabs->setDrawBase(tabs_draw_base_);
    auto* column = static_cast<QVBoxLayout*>(old_center_->layout());
    column->addWidget(pieces_.value(QStringLiteral("rapida")));
    column->addWidget(tabs);
    column->addWidget(canvas_slot_, 1);
    canvas_slot_->show();
    window_.setCentralWidget(old_center_);
    old_center_->show();
}

} // namespace Draw::Zones
