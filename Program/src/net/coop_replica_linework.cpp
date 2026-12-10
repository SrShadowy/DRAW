// CoopReplica: Linework (F14/C3b). Separado de coop_replica.cpp (teto G5).

#include "coop_replica.hpp"

namespace Draw::Coop {

bool CoopReplica::ApplyLineworkOp(const LineworkOpMsg& op) {
    if (pending_commit_ || op.seq <= last_seq_) {
        return false;
    }
    Layer* layer = canvas_.FindLayerById(op.layer_id);
    if (!layer || !layer->IsLinework() || !layer->Linework() ||
        !ReplaceLineworkModel(*layer->Linework(), op.strokes)) {
        return false;
    }
    last_seq_ = op.seq;   // o COMMIT dos tiles oficiais vem com seq maior
    canvas_.SetModified(true);
    return true;
}

} // namespace Draw::Coop
