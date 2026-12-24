// CoopClient: estrutura de camadas (F14/C3a, ficha 16 §6c). Separado de coop_client_edit.cpp (teto G5).
// O convidado mostra a propria mudanca na hora (a UI ja a fez) e manda a DIFERENCA ao Host; a
// LAYER_TREE que volta e a verdade e substitui o que estiver aqui.

#include "coop_client.hpp"
#include "net_text.hpp"

namespace Draw::Coop {

CanEditFn CoopClient::MyPermissions() const {
    // Sem olhar se a camada existe no documento local (ele ja tem a mudanca, ex.: camada removida).
    return [this](int32_t id) {
        switch (replica_->Mode()) {
            case RoomMode::Free:
                return true;
            case RoomMode::HostOnly:
                return false;
            case RoomMode::PerLayer:
                return replica_->OwnerOf(id) == my_id_;
        }
        return false;
    };
}

LayerEditRequestMsg CoopClient::PendingLayerEdits() const {
    return DiffTree(expected_tree_, CaptureTree(*document_), MyPermissions());
}

std::optional<RejectedReason> CoopClient::CheckLocalLayerEdits() const {
    if (!SessionAlive() || !document_) {
        return std::nullopt;
    }
    const LayerEditRequestMsg request = PendingLayerEdits();
    if (request.edits.empty()) {
        return std::nullopt;
    }
    // Mesmas regras do Host, sobre o estado que ele conhece.
    Canvas official(document_->Width(), document_->Height(), document_->DPI());
    if (!ApplyTree(official, expected_tree_)) {
        return RejectedReason::Invalid;
    }
    return ValidateLayerEdits(official, request, MyPermissions(), replica_->Mode() != RoomMode::HostOnly);
}

void CoopClient::RevertLocalLayerEdits() {
    if (document_ && ApplyTree(*document_, expected_tree_)) {
        emit layersChanged(-1);
    }
}

void CoopClient::PublishLocalLayerEdits() {
    if (!SessionAlive() || CheckLocalLayerEdits()) {
        return;   // invalido: a UI ja desfez (ou a proxima arvore oficial desfaz)
    }
    LayerEditRequestMsg request = PendingLayerEdits();
    if (request.edits.empty()) {
        return;
    }
    request.client_ref = ++next_ref_;
    MarkAction();
    SendReliable(MsgType::LayerEditRequest, Encode(request));
    expected_tree_ = CaptureTree(*document_);   // a proxima diferenca nao repete esta
}

void CoopClient::HandleLayerTree(const Frame& frame) {
    const auto tree = DecodeLayerTree(frame.payload);
    // O que a UI mudou e ainda nao saiu vai ANTES: aplicar a arvore apagaria a mudanca.
    PublishLocalLayerEdits();
    if (!tree || !replica_->ApplyLayerTree(*tree)) {
        Fail(NetText::tr("A sala enviou uma edição inválida."));
        return;
    }
    expected_tree_ = tree->nodes;
    emit layersChanged(-1);
}

void CoopClient::RequestMergeDown(int32_t layer_id) {
    if (SessionAlive()) {
        MarkAction();
        SendReliable(MsgType::LayerOpRequest,
                     Encode(LayerOpRequestMsg{++next_ref_, LayerOpKind::MergeDown, {}, layer_id}));
    }
}

void CoopClient::RequestDuplicate(int32_t layer_id) {
    if (SessionAlive()) {
        MarkAction();
        SendReliable(MsgType::LayerOpRequest,
                     Encode(LayerOpRequestMsg{++next_ref_, LayerOpKind::Duplicate, {}, layer_id}));
    }
}

void CoopClient::RequestMergeShown(bool flatten) {
    if (SessionAlive()) {
        MarkAction();
        const LayerOpKind kind = flatten ? LayerOpKind::Flatten : LayerOpKind::MergeVisible;
        SendReliable(MsgType::LayerOpRequest, Encode(LayerOpRequestMsg{++next_ref_, kind, {}, -1}));
    }
}

} // namespace Draw::Coop
