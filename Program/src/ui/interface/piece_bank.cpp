#include "piece_bank.hpp"

#include "../common/ui_text.hpp"
#include "../main_window/startmain.h"
#include "interface_spec.hpp"
#include "small_pieces.hpp"
#include <QDockWidget>
#include <QEvent>
#include <QMenuBar>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>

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
    {"DockLayer", "camadas"},  {"DockHistory", "hist"},          {"DockRecentColors", "cor"},
};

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
    pieces_["naveg"] = navigator_;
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
    if (!color_tabs_ || !navigator_) {
        return;
    }
    const int tab = color_tabs_->indexOf(navigator_);
    const bool apart = spec.IndexOfZoneWith(QStringLiteral("naveg")) >= 0;
    if (apart && tab >= 0) {
        color_tabs_->removeTab(tab);
        Park(navigator_);
    } else if (!apart && tab < 0) {
        color_tabs_->insertTab(1, navigator_, navigator_title_);
    }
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

QWidget* PieceBank::MakeOwnPiece(const QString& id) {
    ToolPanelWidget& panel = *window_.GetToolPanelWidget();
    CanvasWidget& canvas = *window_.GetCanvasWidget();
    if (id == "menub") {
        return MakeMenuButton(*menu_bar_, parking_);
    }
    if (id == "desf") {
        return MakeUndoRedo(canvas, parking_);
    }
    if (id == "vista") {
        return MakeViewControls(canvas, parking_);
    }
    if (id == "tam") {
        return MakeSliderMirror(UiText::tr("Tamanho"), *panel.SizeSlider(), *panel.SizeValue(), parking_);
    }
    if (id == "opa") {
        return MakeSliderMirror(UiText::tr("Densidade"), *panel.DensitySlider(), *panel.DensityValue(), parking_);
    }
    if (id == "tools") {
        return new ToolGrid(panel, parking_);
    }
    if (id == "interface") {
        QToolButton* button = MakeBarButton(UiText::tr("Interface"), UiText::tr("Trocar de interface"), parking_);
        connect(button, &QToolButton::clicked, this, [this, button]() { emit interfacePickRequested(button); });
        return button;
    }
    if (id == "imers") {
        QToolButton* button = MakeBarButton(UiText::tr("Imersivo"), UiText::tr("Recolher tudo para as bordas (Tab)"),
                                            parking_);
        connect(button, &QToolButton::clicked, this, &PieceBank::immersiveRequested);
        return button;
    }
    return nullptr;
}

} // namespace Draw::Zones
