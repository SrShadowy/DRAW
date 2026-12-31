// Tomar o centro da janela e devolvê-lo, sempre com ela aberta ou por abrir.
#include "live_shell.hpp"

#include "../main_window/startmain.h"
#include "../tool_panels/tool_panel_widget.hpp"
#include "../tool_panels/tool_strip_widget.hpp"
#include "float_frame.hpp"
#include "panel_mover.hpp"
#include "piece_bank.hpp"
#include <QApplication>
#include <memory>

namespace Draw::Zones {

LiveShell* LiveShell::Install(StartMain& window) {
    // Antes de mexer em qualquer painel: a partir daqui as gravações repetem o arranjo que já existia.
    const auto shell_of_window = std::make_shared<QPointer<LiveShell>>();
    window.HandDockLayoutOver([shell_of_window]() {
        if (*shell_of_window) {
            (*shell_of_window)->ToggleImmersive();
        }
    });
    auto* bank = new PieceBank(window);
    auto* shell = new LiveShell(window, *bank);
    *shell_of_window = shell;
    window.setCentralWidget(shell);
    qApp->installEventFilter(shell);
    return shell;
}

void LiveShell::Uninstall() {
    qApp->removeEventFilter(this);
    disconnect(&window_, nullptr, this, nullptr);
    disconnect(window_.GetToolPanelWidget()->GetToolStrip(), nullptr, this, nullptr);
    disconnect(&bank_, nullptr, this, nullptr);
    ClosePanel();
    away_timer_.stop();
    mover_->Cancel();
    for (ZoneFrame* frame : frames_) {
        frame->Clear();
    }
    for (FloatFrame* frame : floats_) {
        frame->Clear();
        frame->hide();
    }
    StartMain& window = window_;
    bank_.GiveBack(*this);   // a janela troca o centro e manda apagar esta casca na volta do laço
    window.TakeDockLayoutBack();
}

} // namespace Draw::Zones
