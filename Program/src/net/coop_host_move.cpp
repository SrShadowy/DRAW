// CoopHost: mover por comando (coop_move.hpp), do anfitrião e dos convidados.

#include "coop_host.hpp"
#include "coop_c4_messages.hpp"

#include <utility>

namespace Draw::Coop {

uint64_t CoopHost::EditStamp() const {
    return authority_ ? authority_->LastSeq() : 0;
}

MoveSent CoopHost::SubmitMove(const MoveBase& base, PlaneMove move) {
    MoveSent sent;
    if (!authority_ || !config_.document || !move.Any()) {
        return sent;
    }
    const std::string name = TakeEditName(kEditStepName);
    for (const auto& [plane, before] : base.planes) {
        const auto commit = authority_->CommitLocalMove(plane, before, move, base.stamp);
        if (!commit) {
            sent.as_tiles.push_back(plane);
            continue;
        }
        if (commit->tiles.empty()) {
            continue;
        }
        host_join_next_ = sent.any;
        host_step_ = {name, LayerOfPlane(plane)};
        RecordHostUndo(*commit);
        host_join_next_ = false;
        BroadcastCommit(*commit);
        sent.any = true;
    }
    return sent;
}

void CoopHost::HandleMoveSubmit(Peer& peer, const Frame& frame) {
    const auto msg = DecodeMoveSubmit(frame.payload);
    if (!msg) {
        Reject(peer, RejectReason::ProtocolError, "pedido de mover invalido");
        return;
    }
    if (IsRepeatedRequest(peer, msg->client_ref)) {
        return;
    }
    uint32_t ref = msg->client_ref;   // um por plano, seguidos
    for (const int32_t plane : msg->planes) {
        peer.link.last_request_ref = ref;
        std::optional<RejectedReason> rejection;
        const auto commit = authority_->ApplyMove(peer.info.peer_id, ref, plane, msg->move, rejection);
        if (commit) {
            BroadcastCommit(*commit);
        } else {
            SendRejected(peer, ref, rejection.value_or(RejectedReason::Invalid));
        }
        ++ref;
    }
}

} // namespace Draw::Coop
