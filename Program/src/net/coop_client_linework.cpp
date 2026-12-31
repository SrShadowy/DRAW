// CoopClient: Linework (F14/C3b). Separado de coop_client_layers.cpp (teto G5).
// A UI ja mostrou a previa; o Host devolve o estado oficial e a replica substitui o modelo
// inteiro (inclusive o id provisorio do autor). Os tiles oficiais chegam no COMMIT seguinte.

#include "coop_client.hpp"
#include "net_text.hpp"

namespace Draw::Coop {

void CoopClient::PublishLocalLineworkEdits(int32_t layer_id, const std::vector<LineworkDelta>& deltas) {
    if (!SessionAlive()) {
        return;
    }
    for (const LineworkDelta& d : deltas) {
        LineworkOpRequestMsg request;
        request.client_ref = ++next_ref_;
        request.layer_id = layer_id;
        request.kind = d.kind;
        request.stroke_id = d.stroke_id;   // definitivo em Replace/Remove, provisorio em Add
        request.stroke = d.stroke;
        request.index = d.index;
        request.more_follow = (&d != &deltas.back());
        MarkAction();
        SendReliable(MsgType::LineworkOpRequest, Encode(request));
    }
}

void CoopClient::HandleLineworkOp(const Frame& frame) {
    std::optional<LineworkOpMsg> op;
    const bool readable = replica_->GatherLineworkState(frame.payload, op);
    if (readable && !op) {
        return;   // faltam pedaços
    }
    if (!readable || !replica_->ApplyLineworkOp(*op)) {
        Fail(NetText::tr("A sala enviou uma edição inválida."));
        return;
    }
    emit lineworkChanged(op->layer_id);
}

} // namespace Draw::Coop
