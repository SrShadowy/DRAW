// CoopHost: Linework (F14/C3b, ficha 16 mensagem 52). Separado de coop_host_layers.cpp (teto G5).
// O anfitriao edita o modelo oficial pela propria UI: aqui so difunde o ESTADO. O convidado manda
// a intencao; a autoridade aplica, aloca o id, re-rasteriza, e o Host difunde estado + tiles.

#include "coop_host.hpp"

#include "../core/base/logger.hpp"
#include "../core/linework/linework_model.hpp"

#include <utility>

namespace Draw::Coop {

void CoopHost::BroadcastLineworkState(int32_t layer_id, uint16_t author, uint32_t client_ref) {
    if (!authority_) {
        return;
    }
    LineworkOpMsg state;
    state.seq = authority_->NextSeq();
    state.author = author;
    state.client_ref = client_ref;
    state.layer_id = layer_id;
    const Layer* layer = config_.document->FindLayerById(layer_id);
    if (layer && layer->Linework()) {
        state.strokes = CaptureLinework(*layer->Linework());
    }
    const Bytes whole = Encode(state);
    if (whole.size() <= kMaxLineworkStateBytes) {
        for (const Bytes& part : SplitLineworkState(whole)) {
            BroadcastEdit(MsgType::LineworkOp, part);
        }
    } else {
        // Os convidados seguem com os traços de antes; o desenho chega certo, pelo COMMIT.
        LOG_WARN("Coop", "Camada de Linework {} grande demais para a sala: {} bytes", layer_id, whole.size());
    }
    emit lineworkChanged(layer_id);
}

void CoopHost::PublishLocalLineworkEdits(int32_t layer_id, const std::vector<LineworkDelta>& deltas) {
    // A UI do anfitriao ja mutou o modelo oficial; nao ha delta a aplicar, so estado a difundir.
    if (!config_.document->FindLayerById(layer_id)) {
        return;
    }
    BroadcastLineworkState(layer_id, kHostPeerId, ++next_local_ref_);
    // Um COMMIT com todos os tiles ativos MAIS a area suja (para limpar tiles que esvaziaram).
    RectI dirty;
    for (const LineworkDelta& d : deltas) {
        dirty = UnionRect(dirty, d.dirty);
    }
    BroadcastCommit(authority_->CommitLineworkArea(kHostPeerId, ++next_local_ref_, layer_id, dirty));
}

void CoopHost::HandleLineworkOpRequest(Peer& peer, const Frame& frame) {
    const auto request = DecodeLineworkOpRequest(frame.payload);
    if (!request) {
        Reject(peer, RejectReason::ProtocolError, "operacao de linework invalida");
        return;
    }
    if (IsRepeatedRequest(peer, request->client_ref)) {
        return;
    }
    std::optional<RejectedReason> rejection;
    const auto dirty = authority_->ApplyLineworkOp(peer.info.peer_id, *request, rejection);
    LinkState& link = peer.link;
    if (dirty) {
        link.linework_dirty = UnionRect(link.linework_dirty, *dirty);
    } else {
        // Previa recusada: cobre a folha inteira para limpar qualquer tile que ela tenha criado.
        const RectI whole(0, 0, config_.document->Width(), config_.document->Height());
        link.linework_dirty = UnionRect(link.linework_dirty, whole);
        if (!link.linework_rejection) {
            link.linework_rejection = rejection.value_or(RejectedReason::Invalid);
        }
    }
    if (request->more_follow) {
        return;
    }
    const RectI area = std::exchange(link.linework_dirty, RectI());
    if (const auto refused = std::exchange(link.linework_rejection, std::nullopt)) {
        // O convidado ja mostrou a previa: o estado oficial, a seguir, a desfaz.
        SendRejected(peer, request->client_ref, *refused);
    }
    BroadcastLineworkState(request->layer_id, peer.info.peer_id, request->client_ref);
    BroadcastCommit(authority_->CommitLineworkArea(peer.info.peer_id, request->client_ref,
                                                    request->layer_id, area));
}

} // namespace Draw::Coop
