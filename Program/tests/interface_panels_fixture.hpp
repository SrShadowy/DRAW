#pragma once

// Janela com uma interface por zonas e a mão que arrasta painéis: InterfacePanelsUi e InterfaceTabOrderUi.

#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/color/color_palette_widget.hpp"
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/interface/float_frame.hpp"
#include "../src/ui/interface/interface_choice.hpp"
#include "../src/ui/interface/interface_file.hpp"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/live_shell.hpp"
#include "../src/ui/interface/panel_box.hpp"
#include "../src/ui/interface/piece_bank.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "canvas_pixel_hash.hpp"
#include "event_wait.hpp"
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <iostream>

using namespace Draw;
using namespace Draw::Zones;

namespace {

constexpr QSize kWindow(1500, 950);
constexpr int kWaitMs = 3000;
constexpr int kDragSteps = 6;
constexpr int kSlideMs = 260;   // passa do deslize das zonas
int g_failures = 0;

void Check(bool ok, const QString& what) {
    if (!ok) {
        ++g_failures;
        std::cerr << "FALHOU: " << what.toStdString() << std::endl;
    }
}

void Shot(QWidget& widget, const QString& name) {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!folder.isEmpty()) {
        widget.grab().save(QDir(folder).filePath(QStringLiteral("paineis_%1.png").arg(name)));
    }
}

void Send(QWidget& target, QEvent::Type type, const QPoint& global, Qt::MouseButtons held) {
    const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, target.mapFromGlobal(global), global, button, held, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
}

// Pega `grip` no ponto e leva até `to`, como a mão: vários movimentos, com o laço rodando.
void Drag(QWidget& grip, const QPoint& from, const QPoint& to, const std::function<void()>& before_drop = {}) {
    Send(grip, QEvent::MouseButtonPress, from, Qt::LeftButton);
    for (int i = 1; i <= kDragSteps; ++i) {
        Send(grip, QEvent::MouseMove, from + (to - from) * i / kDragSteps, Qt::LeftButton);
        QApplication::processEvents();
    }
    if (before_drop) {
        before_drop();
    }
    Send(grip, QEvent::MouseButtonRelease, to, Qt::NoButton);
    QApplication::processEvents();
    QApplication::processEvents();
}

struct Panels {
    StartMain window;
    LiveShell* shell = nullptr;

    explicit Panels(const QString& request) {
        window.resize(kWindow);
        shell = InstallInterface(window, request);
        window.show();
        QApplication::processEvents();
    }
    // O nome (ou o botão) por onde se pega o painel.
    [[nodiscard]] QWidget* Grip(const QString& id) const {
        for (QToolButton* name : shell->findChildren<QToolButton*>("panelName_" + id)) {
            if (name->isVisible()) {
                return name;
            }
        }
        for (const ZoneId zone : kAllZones) {
            for (const ZoneFrame::ShownPiece& piece : shell->Frame(zone).Pieces()) {
                if (piece.id == id && piece.as_button && piece.widget->isVisible()) {
                    return piece.widget;
                }
            }
        }
        return nullptr;
    }
    [[nodiscard]] PanelBox* Box(const QString& id) const {
        for (PanelBox* box : shell->findChildren<PanelBox*>()) {
            if (box->isVisible() && box->Panels().contains(id)) {
                return box;
            }
        }
        return nullptr;
    }
    void Move(const QString& id, const QPoint& to_in_shell, const std::function<void()>& before_drop = {}) {
        QWidget* grip = Grip(id);
        Check(grip != nullptr, "dá para pegar " + id);
        if (grip) {
            Drag(*grip, grip->mapToGlobal(grip->rect().center()), shell->mapToGlobal(to_in_shell), before_drop);
        }
    }
    [[nodiscard]] QRect RectOf(const QString& id) const {
        const PanelBox* box = Box(id);
        return box ? QRect(box->mapTo(shell, QPoint(0, 0)), box->size()) : QRect();
    }
    [[nodiscard]] const InterfaceSpec& Spec() const { return shell->Spec(); }
};

} // namespace
