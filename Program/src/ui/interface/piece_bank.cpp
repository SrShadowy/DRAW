#include "piece_bank.hpp"

#include "../color/color_palette_widget.hpp"
#include "../color/color_sliders_widget.hpp"
#include "../color/color_wheel_widget.hpp"
#include "../color/recent_color_strip.hpp"
#include "../common/segmented_tabs.hpp"
#include "../common/ui_text.hpp"
#include "../layers/layer_panel_widget.hpp"
#include "../main_window/startmain.h"
#include "../workspace/window_layout_builder.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "../tool_panels/tool_strip_widget.hpp"
#include "interface_spec.hpp"
#include "tool_options.hpp"
#include <QDockWidget>
#include <QEvent>
#include <QMenuBar>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace Draw::Zones {

namespace {

struct DockPiece {
    const char* dock;
    const char* piece;
};
// A Sala fica de fora: ela abre e fecha sozinha com a conexão e continua sendo um painel encaixado.
constexpr DockPiece kDockPieces[] = {
    {"DockTool", "pinceis"},   {"DockBrushStabilizer", "estab"}, {"DockBrushBasic", "basico"},
    {"DockBrushMore", "mais"}, {"DockScratchpad", "rasc"},       {"DockColor", "cor"},
    {"DockLayer", "camadas"},  {"DockHistory", "hist"},          {"DockRecentColors", "recentes"},
};
constexpr char kNavigator[] = "naveg";
constexpr char kRecentColors[] = "recentes";
constexpr int kLargeSwatchPx = 26;

} // namespace

PieceBank::PieceBank(StartMain& window) : QObject(&window), window_(window), parking_(new QWidget(&window)) {
    parking_->setObjectName(QStringLiteral("zoneParking"));
    parking_->hide();
    if (QWidget* old_center = window_.takeCentralWidget()) {
        old_center->setParent(parking_);
        pieces_["rapida"] = old_center->findChild<QWidget*>("QuickBarScrollArea");
        pieces_["abas"] = old_center->findChild<QWidget*>("DocTabBar");
        canvas_slot_ = old_center->findChild<QWidget*>("canvasSlot");
    }
    TakeFrameBars();
    TakeDocks();
    UseCleanPanels();
    pieces_changed_.setSingleShot(true);
    connect(&pieces_changed_, &QTimer::timeout, this, &PieceBank::piecesInUseChanged);
    connect(window_.GetToolPanelWidget(), &ToolPanelWidget::toolChanged, &pieces_changed_, qOverload<>(&QTimer::start));
}

PieceBank::~PieceBank() = default;

void PieceBank::TakeFrameBars() {
    menu_bar_ = window_.menuBar();
    menu_bar_->setNativeMenuBar(false);
    menu_bar_->setParent(parking_);
    pieces_["menu"] = menu_bar_;
    QStatusBar* status = window_.statusBar();
    status->setParent(parking_);
    status->setSizeGripEnabled(false);
    pieces_["status"] = status;
    // O resto do programa pede menuBar()/statusBar() à janela, que cria outras quando não as tem.
    // As de reserva ficam escondidas; os avisos passam para a barra que está à vista.
    window_.menuBar()->hide();
    QStatusBar* spare = window_.statusBar();
    spare->hide();
    connect(spare, &QStatusBar::messageChanged, status, [status](const QString& text) {
        if (text.isEmpty()) {
            status->clearMessage();
        } else {
            status->showMessage(text);
        }
    });
    if (QToolBar* tools = window_.ToolIconsBar()) {
        window_.removeToolBar(tools);   // some da janela, mas a barra continua valendo por baixo
    }
}

void PieceBank::TakeDocks() {
    color_tabs_ = window_.findChild<QTabWidget*>("colorTabs");
    navigator_ = window_.findChild<QWidget*>("navigator");
    if (color_tabs_) {
        color_tabs_->setTabBarAutoHide(true);   // a Roda não sai da Cor: sozinha, dispensa a aba
    }
    if (color_tabs_ && navigator_) {
        navigator_title_ = color_tabs_->tabText(color_tabs_->indexOf(navigator_));
    }
    for (const DockPiece& entry : kDockPieces) {
        auto* dock = window_.findChild<QDockWidget*>(QLatin1String(entry.dock));
        if (!dock) {
            continue;
        }
        // Fora do layout da janela: se algo o mostrar de novo, ele não empurra o desenho.
        window_.removeDockWidget(dock);
        if (QWidget* content = dock->widget()) {
            content->setParent(parking_);
            pieces_[QLatin1String(entry.piece)] = content;
        }
        dock_pieces_[dock] = QLatin1String(entry.piece);
        dock->installEventFilter(this);
    }
    pieces_[QLatin1String(kNavigator)] = navigator_;
    recent_colors_ = window_.findChild<ColorPaletteWidget*>();
    pieces_[QLatin1String(kRecentColors)] = recent_colors_;
}

void PieceBank::UseCleanTabs() {
    if (!color_tabs_) {
        return;
    }
    UseSegmentedTabs(*color_tabs_);
    if (auto* models = window_.findChild<ColorSlidersWidget*>()->findChild<QTabWidget*>()) {
        UseSegmentedTabs(*models);
        models->setTabText(models->count() - 1, UiText::tr("Cinza"));   // "B/W" não diz nada em português
    }
}

void PieceBank::UseCleanPanels() {
    window_.GetToolPanelWidget()->UseCleanLook();
    window_.GetToolPanelWidget()->GetToolStrip()->SetShortcutHost(window_);
    UseCleanTabs();
    window_.GetLayerPanelWidget()->UseCleanLook();
    if (!recent_colors_) {
        return;
    }
    recent_colors_->SetSwatchSize(kLargeSwatchPx);
    ColorWheelWidget* wheel = window_.GetColorWheelWidget();
    auto* page = wheel ? qobject_cast<QVBoxLayout*>(wheel->parentWidget()->layout()) : nullptr;
    if (page) {
        auto* strip = new RecentColorStrip(window_.SettingsStore(), wheel->parentWidget());
        page->insertWidget(page->indexOf(wheel) + 1, strip);
        connect(strip, &RecentColorStrip::colorPicked, recent_colors_, &ColorPaletteWidget::colorPicked);
    }
}

bool PieceBank::eventFilter(QObject* watched, QEvent* event) {
    const auto dock = dock_pieces_.constFind(watched);
    if (event->type() == QEvent::Show && dock != dock_pieces_.constEnd()) {
        // Escondido só depois do evento: o Qt ainda está no meio de mostrar.
        QTimer::singleShot(0, this, [this, shell = static_cast<QDockWidget*>(watched), id = *dock]() {
            shell->hide();
            emit panelAsked(id);
        });
    }
    return QObject::eventFilter(watched, event);
}

void PieceBank::PrepareFor(const InterfaceSpec& spec) {
    // Sem o botão à vista não haveria como religar a pressão.
    if (auto* pressure = qobject_cast<QToolButton*>(pieces_.value(QStringLiteral("press")));
        pressure && !spec.Shows(QStringLiteral("press"))) {
        pressure->setChecked(true);
    }
    if (!color_tabs_) {
        return;
    }
    const auto uses = [&spec](const char* id) {
        const QString piece = QLatin1String(id);
        return spec.IndexOfZoneWith(piece) >= 0 || spec.IndexOfFloatingWith(piece) >= 0;
    };
    const auto take_out = [this](QWidget* page) {
        if (const int tab = color_tabs_->indexOf(page); tab >= 0) {
            color_tabs_->removeTab(tab);
            Park(page);
        }
    };
    if (navigator_ && uses(kNavigator)) {
        take_out(navigator_);
    } else if (navigator_ && color_tabs_->indexOf(navigator_) < 0) {
        color_tabs_->insertTab(1, navigator_, navigator_title_);
    }
    if (recent_colors_ && uses(kRecentColors)) {
        take_out(recent_colors_);
    } else if (recent_colors_ && color_tabs_->indexOf(recent_colors_) < 0) {
        WindowLayoutBuilder::PlaceRecentColors(window_);
    }
    if (const int tab = color_tabs_->indexOf(recent_colors_); tab >= 0) {
        // Aqui a aba sai arrastando; o botão de destacar dela só apertaria o nome.
        if (QWidget* detach = color_tabs_->tabBar()->tabButton(tab, QTabBar::RightSide)) {
            color_tabs_->tabBar()->setTabButton(tab, QTabBar::RightSide, nullptr);
            detach->deleteLater();
        }
        color_tabs_->setTabToolTip(tab, UiText::tr("Arraste para tirar daqui"));
    }
    SortColorTabs(spec.color_tabs.isEmpty() ? ColorTabPieces() : spec.color_tabs);
}

void PieceBank::SortColorTabs(const QStringList& order) {
    int place = 0;
    for (const QString& id : order) {
        for (int tab = place; tab < color_tabs_->count(); ++tab) {
            if (PieceOfColorTab(tab) == id) {
                color_tabs_->tabBar()->moveTab(tab, place++);
                break;
            }
        }
    }
}

void PieceBank::ShowColorTab(const QString& id) {
    for (int tab = 0; tab < color_tabs_->count(); ++tab) {
        if (PieceOfColorTab(tab) == id) {
            color_tabs_->setCurrentIndex(tab);
        }
    }
}

QTabBar* PieceBank::ColorTabBar() const {
    return color_tabs_ ? color_tabs_->tabBar() : nullptr;
}

QString PieceBank::PieceOfColorTab(int tab) const {
    const QWidget* page = tab >= 0 ? color_tabs_->widget(tab) : nullptr;
    if (page && page == navigator_) {
        return QLatin1String(kNavigator);
    }
    if (page && page == recent_colors_) {
        return QLatin1String(kRecentColors);
    }
    return page ? ColorTabPieces().front() : QString();   // a Roda leva a Cor inteira
}

bool PieceBank::LeavesColorPanel(const QString& id) {
    return id == QLatin1String(kRecentColors);
}

bool PieceBank::IsInUse(const QString& id) const {
    return PieceFitsTool(id, window_.GetToolPanelWidget()->CurrentToolId());
}

QWidget* PieceBank::Take(const QString& id) {
    if (IsSpacer(id)) {
        return nullptr;
    }
    QWidget*& piece = pieces_[id];
    if (!piece) {
        piece = MakeOwnPiece(id);
    }
    return piece;
}

void PieceBank::Park(QWidget* widget) {
    if (widget && widget->parentWidget() != parking_) {
        widget->setParent(parking_);
    }
}

} // namespace Draw::Zones
