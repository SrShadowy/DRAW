// F44 — fluxo de "Imagem → Tamanho do Canvas". Fica num arquivo próprio porque
// document_controller.cpp já está perto do teto de 400 linhas (G5).

#include "document_controller.hpp"
#include "../main_window/startmain.h"
#include "../dialogs/new_canvas_dialog.hpp"
#include "../canvas/canvas_selection_handler.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include "../common/ui_text.hpp"
#include <QMessageBox>
#include <QStatusBar>
#include <QStringList>

namespace Draw {

namespace {

// Lado maior da miniatura da prévia: o dobro do espaço dela, para telas de alta densidade.
constexpr int kPreviewThumbnailPx = 640;

} // namespace

void DocumentController::ResizeCanvas(StartMain& window) {
    auto canvas = window.ActiveCanvas();
    auto* canvas_widget = window.GetCanvasWidget();
    if (!canvas || !canvas_widget) {
        return;
    }
    const bool in_room = canvas_widget->CoopInSession();
    if (in_room && !canvas_widget->CoopCanResize()) {
        QMessageBox::information(&window, UiText::tr("Tamanho do Canvas"),
                                 UiText::tr("Na sala, só o anfitrião muda o tamanho do canvas."));
        return;
    }
    // Um Ctrl+T aberto guarda a posição no canvas antigo: vira o passo dele antes da mudança.
    CanvasSelectionHandler::ConfirmTransform(*canvas_widget);

    NewCanvasDialog dlg(&window);
    dlg.ConfigureForResize(canvas->Width(), canvas->Height(), canvas->DPI());
    const Color32 paper = canvas->PaperColor();
    dlg.SetPreviewDocument(canvas_widget->GetThumbnailImage(kPreviewThumbnailPx, kPreviewThumbnailPx),
                           paper.a == 0 ? QColor(Qt::white) : QColor(paper.r, paper.g, paper.b));
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    const int32_t new_width = dlg.CanvasWidth();
    const int32_t new_height = dlg.CanvasHeight();
    const bool shrinking = new_width < canvas->Width() || new_height < canvas->Height();
    QStringList warnings;
    if (shrinking) {
        warnings << UiText::tr("Diminuir o canvas descarta em definitivo o conteúdo que ficar fora dos novos limites.");
    }
    if (in_room) {
        warnings << UiText::tr("Todos na sala recebem o canvas novo. O desfazer de todos recomeça vazio, e a mudança não "
                    "pode ser desfeita com Ctrl+Z.");
    }
    if (!warnings.isEmpty()) {
        const auto answer = QMessageBox::warning(
            &window, UiText::tr("Tamanho do Canvas"), warnings.join("\n\n") + UiText::tr("\n\nContinuar?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            return;
        }
    }

    canvas_widget->ResizeCanvas(new_width, new_height, dlg.SelectedAnchor(), dlg.CanvasDpi());
}

namespace {

const char* OrientationName(CanvasOrientation op) {
    switch (op) {
    case CanvasOrientation::RotateCw:
        return DRAW_UI_TEXT("Draw::UiText", "Girar Canvas 90° Horário");
    case CanvasOrientation::RotateCcw:
        return DRAW_UI_TEXT("Draw::UiText", "Girar Canvas 90° Anti-horário");
    case CanvasOrientation::Rotate180:
        return DRAW_UI_TEXT("Draw::UiText", "Girar Canvas 180°");
    case CanvasOrientation::FlipHorizontal:
        return DRAW_UI_TEXT("Draw::UiText", "Espelhar Canvas na Horizontal");
    case CanvasOrientation::FlipVertical:
        return DRAW_UI_TEXT("Draw::UiText", "Espelhar Canvas na Vertical");
    }
    return DRAW_UI_TEXT("Draw::UiText", "Girar Canvas");
}

// Quanto tempo o aviso "só na sua tela" fica na barra de status.
constexpr int kLocalViewNoticeMs = 6000;

// Na sala do coop a folha é a do anfitrião: girar/espelhar vale só para quem aplicou, como a vista
// (Visualização → Girar/Espelhar). Espelhar na vertical = espelhar na horizontal e girar 180°.
void ApplyAsLocalView(CanvasWidget& widget, CanvasOrientation op) {
    switch (op) {
    case CanvasOrientation::RotateCw:
        widget.RotateCW();
        return;
    case CanvasOrientation::RotateCcw:
        widget.RotateCCW();
        return;
    case CanvasOrientation::Rotate180:
        widget.RotateCW();
        widget.RotateCW();
        return;
    case CanvasOrientation::FlipHorizontal:
        widget.ToggleFlip();
        return;
    case CanvasOrientation::FlipVertical:
        widget.ToggleFlip();
        widget.RotateCW();
        widget.RotateCW();
        return;
    }
}

} // namespace

void DocumentController::ReorientCanvas(StartMain& window, CanvasOrientation op) {
    auto* canvas_widget = window.GetCanvasWidget();
    if (!window.ActiveCanvas() || !canvas_widget) {
        return;
    }
    // Na sala do coop: só na tela de quem aplicou (a vista), sem mudar a folha nem avisar a sala.
    if (canvas_widget->CoopInSession()) {
        ApplyAsLocalView(*canvas_widget, op);
        window.statusBar()->showMessage(UiText::tr(OrientationName(op)) + UiText::tr(" — na sala, só na sua tela."),
                                        kLocalViewNoticeMs);
        return;
    }
    CanvasSelectionHandler::ReorientCanvas(*canvas_widget, op, OrientationName(op));
}

} // namespace Draw
