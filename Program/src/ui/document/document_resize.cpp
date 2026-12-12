// F44 — fluxo de "Imagem → Tamanho do Canvas". Fica num arquivo próprio porque
// document_controller.cpp já está perto do teto de 400 linhas (G5).

#include "document_controller.hpp"
#include "../main_window/startmain.h"
#include "../dialogs/new_canvas_dialog.hpp"
#include <QMessageBox>

namespace Draw {

void DocumentController::ResizeCanvas(StartMain& window) {
    auto canvas = window.ActiveCanvas();
    auto* canvas_widget = window.GetCanvasWidget();
    if (!canvas || !canvas_widget) {
        return;
    }
    if (canvas_widget->CoopInSession()) {
        QMessageBox::information(&window, "Tamanho do Canvas",
                                 "Redimensionar o canvas não está disponível durante uma sessão "
                                 "do Draw Coop.");
        return;
    }

    NewCanvasDialog dlg(&window);
    dlg.ConfigureForResize(canvas->Width(), canvas->Height(), canvas->DPI());
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    const int32_t new_width = dlg.CanvasWidth();
    const int32_t new_height = dlg.CanvasHeight();
    const bool shrinking = new_width < canvas->Width() || new_height < canvas->Height();
    if (shrinking) {
        const auto answer = QMessageBox::warning(
            &window, "Tamanho do Canvas",
            "Diminuir o canvas descarta em definitivo o conteúdo que ficar fora dos novos "
            "limites.\n\nContinuar?",
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            return;
        }
    }

    canvas_widget->ResizeCanvas(new_width, new_height, dlg.SelectedAnchor(), dlg.CanvasDpi());
}

} // namespace Draw
