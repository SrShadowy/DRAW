// CoopReplica: a fila de desfazer e refazer do convidado (F39d por gesto, F14 à espera do Host).

#include "coop_replica.hpp"

#include <utility>

namespace Draw::Coop {

namespace {

using Steps = std::vector<CoopUndoUnits::Step>;

// O gesto de cada tecla que espera já aparece do outro lado do histórico, a mais nova no topo.
void MoveWaiting(const CoopUndoUnits& from, const std::deque<uint64_t>& waiting, Steps& to) {
    for (const uint64_t group : waiting) {
        to.push_back(from.StepOf(group));
    }
}

} // namespace

bool CoopReplica::AskUndo() {
    return requests_.Ask(CoopHistoryRequests::Kind::Undo, own_undo_);
}

bool CoopReplica::AskRedo() {
    return requests_.Ask(CoopHistoryRequests::Kind::Redo, own_redo_);
}

std::optional<CoopHistoryRequests::Ready> CoopReplica::TakeReadyRequest() {
    if (spectator_) {
        requests_.DropWaiting();   // o Host recusaria; se voltar a pintar, não desfaz de surpresa
        return std::nullopt;
    }
    return requests_.TakeReady(own_undo_, own_redo_);
}

void CoopReplica::TagRequest(uint32_t client_ref, bool join_previous, const CoopHistoryRequests::Ready& ready,
                             uint64_t seq) {
    const CoopUndoUnits::Step& step = ready.unit.step;
    if (ready.kind == CoopHistoryRequests::Kind::Undo) {
        own_redo_.Tag(client_ref, join_previous, step.name, step.layer_id);
        requests_.RememberSent(client_ref, {ready.unit.group, seq, step});
    } else {
        own_undo_.Tag(client_ref, join_previous, step.name, step.layer_id);
    }
}

void CoopReplica::ForgetRequest(uint32_t client_ref, RejectedReason reason) {
    own_undo_.Forget(client_ref);
    own_redo_.Forget(client_ref);
    const auto sent = requests_.TakeSent(client_ref);
    // Barrado por um gesto meu mais novo na mesma área: desfeito esse, o passo volta a valer. Sem um
    // meu por cima, quem mudou a área foi outra pessoa, e o passo repetiria a recusa para sempre.
    if (sent && reason == RejectedReason::Conflict && own_undo_.HasNewerThan(sent->group)) {
        own_undo_.Restore(sent->group, sent->seq, sent->step);
    }
}

SessionHistory CoopReplica::OwnHistory() const {
    using Kind = CoopHistoryRequests::Kind;
    static const std::deque<uint64_t> kNone;
    const auto& undoing = requests_.Waiting(Kind::Undo) ? requests_.Groups() : kNone;
    const auto& redoing = requests_.Waiting(Kind::Redo) ? requests_.Groups() : kNone;
    SessionHistory history{own_undo_.Steps(undoing), own_redo_.Steps(redoing)};
    MoveWaiting(own_redo_, redoing, history.done);
    MoveWaiting(own_undo_, undoing, history.undone);
    return history;
}

} // namespace Draw::Coop
