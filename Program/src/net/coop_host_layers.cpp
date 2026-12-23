// CoopHost: estrutura de camadas (F14/C3a, ficha 16 §6c). Separado de coop_host_edit.cpp (teto G5).
// Ordem no fio = ordem de `seq`: a replica recusa seq fora de ordem.

#include "coop_host.hpp"

namespace Draw::Coop {

void CoopHost::PublishLayerTree(bool force) {
    if (!authority_) {
        return;
    }
    LayerTree tree = CaptureTree(*config_.document);
    if (!force && tree == last_tree_) {
        return;
    }
    last_tree_ = tree;
    BroadcastEdit(MsgType::LayerTree, Encode(LayerTreeMsg{authority_->NextSeq(), std::move(tree)}));
}

void CoopHost::PublishLocalLayerEdits() {
    PublishLayerTree();
}

void CoopHost::HandleLayerEditRequest(Peer& peer, const Frame& frame) {
    const auto request = DecodeLayerEditRequest(frame.payload);
    if (!request) {
        Reject(peer, RejectReason::ProtocolError, "pedido de estrutura invalido");
        return;
    }
    if (IsRepeatedRequest(peer, request->client_ref)) {
        return;
    }
    std::vector<int32_t> created;
    if (const auto rejection = authority_->EditLayers(peer.info.peer_id, *request, created)) {
        SendRejected(peer, request->client_ref, *rejection);
        PublishLayerTree(/*force=*/true);   // o convidado ja mostrou a mudanca: volta ao oficial
        return;
    }
    PublishLayerTree();
    for (int32_t id : created) {
        BroadcastLayerOwner(id);
    }
    emit layersChanged(-1);
    emit ownersChanged();
}

void CoopHost::ExecuteMergeDown(uint16_t peer, uint32_t client_ref, int32_t layer_id,
                                std::optional<RejectedReason>& rejection) {
    std::optional<CommitResult> mask_commit;
    const auto commit = authority_->MergeDown(peer, client_ref, layer_id, rejection, &mask_commit);
    if (!commit) {
        return;
    }
    BroadcastCommit(*commit);   // pixels da de baixo primeiro (seq menor); depois some a de cima
    if (mask_commit) {
        BroadcastCommit(*mask_commit);
    }
    PublishLayerTree();
    emit layersChanged(peer == kHostPeerId ? commit->header.layer_id : -1);
}

void CoopHost::ExecuteDuplicate(uint16_t peer, uint32_t client_ref, int32_t layer_id,
                                std::optional<RejectedReason>& rejection) {
    const auto copy = authority_->Duplicate(peer, layer_id, rejection);
    if (!copy) {
        return;
    }
    PublishLayerTree();         // a copia passa a existir em todos...
    BroadcastLayerOwner(*copy);
    const Layer* copy_layer = config_.document->FindLayerById(*copy);
    if (copy_layer && copy_layer->IsLinework() && copy_layer->Linework()) {
        BroadcastLineworkState(*copy, peer, client_ref);   // ...e o modelo vetorial (C3b)
    }
    BroadcastCommit(authority_->ContentCommit(peer, client_ref, CommitKind::LayerCopy, *copy));   // ...e os pixels
    if (copy_layer && copy_layer->HasMask()) {
        BroadcastCommit(authority_->ContentCommit(peer, client_ref, CommitKind::LayerCopy, MaskPlaneOf(*copy)));
    }
    emit layersChanged(peer == kHostPeerId ? *copy : -1);
    emit ownersChanged();
}

void CoopHost::ExecuteMergeShown(uint16_t peer, uint32_t client_ref, bool flatten,
                                 std::optional<RejectedReason>& rejection) {
    const auto merged = authority_->MergeShown(peer, flatten, rejection);
    if (!merged) {
        return;
    }
    PublishLayerTree();   // a camada nova passa a existir e as de origem saem em todos...
    BroadcastLayerOwner(*merged);
    BroadcastCommit(authority_->ContentCommit(peer, client_ref, CommitKind::LayerMerge, *merged));   // ...e os pixels
    emit layersChanged(peer == kHostPeerId ? *merged : -1);
    emit ownersChanged();
}

void CoopHost::RequestMergeShown(bool flatten) {
    std::optional<RejectedReason> rejection;
    if (authority_) {
        ExecuteMergeShown(kHostPeerId, ++next_local_ref_, flatten, rejection);
    }
    if (rejection) {
        emit editRejected(DescribeRejected(*rejection));
    }
}

void CoopHost::RequestMergeDown(int32_t layer_id) {
    std::optional<RejectedReason> rejection;
    if (authority_) {
        ExecuteMergeDown(kHostPeerId, ++next_local_ref_, layer_id, rejection);
    }
    if (rejection) {
        emit editRejected(DescribeRejected(*rejection));
    }
}

void CoopHost::RequestDuplicate(int32_t layer_id) {
    std::optional<RejectedReason> rejection;
    if (authority_) {
        ExecuteDuplicate(kHostPeerId, ++next_local_ref_, layer_id, rejection);
    }
    if (rejection) {
        emit editRejected(DescribeRejected(*rejection));
    }
}

} // namespace Draw::Coop
