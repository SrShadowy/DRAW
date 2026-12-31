// CoopController: queda e retomada de conexão (F35). Separado de coop_controller_edit.cpp (teto G5).
//
// Enquanto a conexão está caída a tela não trava: o aviso de "reconectando" vem pela notificação de
// rede e as ações do usuário ficam na fila da sessão. Aqui ficam os dois casos que mexem na janela:
// outro participante caiu ou voltou, e a retomada que precisou recarregar o documento inteiro.

#include "coop_controller.hpp"

#include "../main_window/startmain.h"
#include "../canvas/canvas_pointer_handler.hpp"
#include "../canvas/canvas_selection_handler.hpp"
#include "../canvas/canvas_sheet_guide_handler.hpp"
#include "../canvas/canvas_stroke_queue.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../layers/layer_panel_widget.hpp"
#include "../layers/layer_thumbnail_service.hpp"
#include "../canvas/navigator_widget.hpp"
#include "../common/ui_text.hpp"

#include <QStatusBar>

namespace Draw {

namespace {
constexpr int kPeerLinkMessageMs = 5000;
} // namespace

void CoopController::AttachResumeSession(Coop::CoopSession* session) {
    connect(session, &Coop::CoopSession::remotePeerLink, this, &CoopController::OnPeerLink);
    connect(session, &Coop::CoopSession::documentAboutToReload, this,
            &CoopController::OnDocumentAboutToReload);
    connect(session, &Coop::CoopSession::documentReloaded, this, &CoopController::OnDocumentReloaded);
    connect(session, &Coop::CoopSession::sheetShifted, this, [this](double dx, double dy) {
        CanvasSheetGuideHandler::FollowShift(*window_.GetCanvasWidget(), session_canvas_, dx, dy);
    });
}

void CoopController::OnPeerLink(quint16 peer_id, bool online) {
    const QString nick = NickOf(peer_id);
    if (online) {
        away_peers_.erase(peer_id);
    } else {
        away_peers_.insert(peer_id);
    }
    RefreshRoomPanel();
    window_.statusBar()->showMessage(online ? nick + UiText::tr(" reconectou.") : nick + UiText::tr(" caiu, reconectando..."),
                                     kPeerLinkMessageMs);
    if (!online) {
        // Ele continua na sala (mesmas camadas); só o cursor e a prévia do traço dele somem.
        window_.GetCanvasWidget()->CoopCursors().Remove(peer_id);
        window_.GetCanvasWidget()->CoopStrokes().RemovePeer(peer_id);
        RepaintIfShowingSession();
    }
}

void CoopController::OnDocumentAboutToReload() {
    if (ShowingSessionCanvas()) {
        // O que a caneta já fez e ainda espera na fila faz parte do traço: sem isto ele sairia cortado.
        CanvasStrokeQueue::Flush(*window_.GetCanvasWidget());
        // O traço em andamento termina pelo caminho normal, ainda sobre o conteúdo antigo: o fim
        // dele entra na fila da sessão e o Host fecha o traço.
        CanvasPointerHandler::EndStrokeNow(*window_.GetCanvasWidget());
        // F22d: a prévia do liquify é só desta tela e o documento vai ser trocado: sai sem enviar.
        CanvasLiquifyHandler::Cancel(*window_.GetCanvasWidget());
        CanvasSelectionHandler::AbandonGestures(*window_.GetCanvasWidget());
    }
}

void CoopController::OnDocumentReloaded() {
    local_stroke_ref_ = 0;
    pending_pastes_.clear();
    // As camadas foram recriadas com os mesmos ids: as miniaturas guardadas são do conteúdo antigo.
    LayerThumbnailService::ClearCache();
    // As prévias dos traços dos outros eram do conteúdo antigo (Clear também solta o canvas).
    window_.GetCanvasWidget()->CoopStrokes().Clear();
    window_.GetCanvasWidget()->CoopStrokes().Bind(session_canvas_.get());
    if (!ShowingSessionCanvas()) {
        return;   // ao voltar para a aba da sala, a janela liga o canvas de novo
    }
    CanvasWidget* canvas = window_.GetCanvasWidget();
    applying_layer_change_ = true;   // religar os painéis não é edição local
    canvas->History().Clear();       // os passos guardados apontavam para as camadas antigas
    canvas->SetCanvas(session_canvas_, canvas->HistoryShared());
    window_.GetLayerPanelWidget()->SetCanvas(session_canvas_);
    window_.GetNavigatorWidget()->SetCanvas(session_canvas_);
    emit canvas->canvasCropped();    // o tamanho pode ser outro: rodapé e navegador
    applying_layer_change_ = false;
}

} // namespace Draw
