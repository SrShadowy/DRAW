// CoopClient: C4 (DELTA_SUBMIT com CAS, UNDO_REQUEST, verificacao de checksum e Espectador).
// Separado de coop_client_edit.cpp (teto G5).

#include "coop_client.hpp"
#include "coop_c4_messages.hpp"
#include "coop_tiles.hpp"

namespace Draw::Coop {

bool CoopClient::IsSpectator() const {
    return replica_ && replica_->IsSpectator();
}

bool CoopClient::CanUndoInSession() const {
    return SessionAlive() && !replica_->IsSpectator() && replica_->LastOwnUndoSeq() != 0;
}

void CoopClient::RequestUndo() {
    if (!CanUndoInSession()) {
        return;
    }
    const uint64_t seq = replica_->LastOwnUndoSeq();
    replica_->PopOwnUndoSeq(seq);
    const uint32_t ref = ++next_ref_;
    MarkAction();
    SendReliable(MsgType::UndoRequest, Encode(UndoRequestMsg{ref, seq}));
}

bool CoopClient::CanRedoInSession() const {
    return SessionAlive() && !replica_->IsSpectator() && replica_->LastOwnRedoSeq() != 0;
}

void CoopClient::RequestRedo() {
    if (!CanRedoInSession()) {
        return;
    }
    const uint64_t seq = replica_->LastOwnRedoSeq();
    replica_->PopOwnRedoSeq(seq);
    const uint32_t ref = ++next_ref_;
    MarkAction();
    SendReliable(MsgType::RedoRequest, Encode(RedoRequestMsg{ref, seq}));
}

void CoopClient::SubmitDelta(int32_t layer_id, const TileList& tiles, const OldTiles& old_tiles) {
    const auto doc = Document();
    if (!SessionAlive() || !doc || tiles.empty()) {
        return;
    }
    const Layer* layer = doc->FindLayerById(layer_id);
    if (!layer || layer->Type() != LayerType::Raster) {
        return;
    }
    DeltaSubmitMsg msg;
    msg.client_ref = ++next_ref_;
    MarkAction();
    msg.layer_id = layer_id;
    size_t bytes = kDeltaHeaderBytes;
    replica_->RememberPending(msg.client_ref, layer_id, old_tiles);
    for (const auto& [tx, ty] : tiles) {
        DeltaTileEntry entry;
        entry.tx = tx;
        entry.ty = ty;
        entry.base_version = replica_->TileVersion(layer_id, tx, ty);
        EncodeTilePayload(layer->Grid().GetTile(tx, ty), entry.encoding, entry.data);
        // Nao cabe no quadro atual: envia a parte e continua na proxima.
        const size_t entry_bytes = kDeltaTileHeaderBytes + entry.data.size();
        if (!msg.tiles.empty() && bytes + entry_bytes > kMaxFramePayload) {
            msg.more = true;
            SendReliable(MsgType::DeltaSubmit, Encode(msg));
            msg.tiles.clear();
            msg.more = false;
            bytes = kDeltaHeaderBytes;
        }
        bytes += entry_bytes;
        msg.tiles.push_back(std::move(entry));
    }
    SendReliable(MsgType::DeltaSubmit, Encode(msg));
}

void CoopClient::HandleLayerChecksum(const Frame& frame) {
    const auto msg = DecodeLayerChecksum(frame.payload);
    const auto doc = Document();
    // Pedido efêmero: só com conexão (fora dela, o próximo checksum repete a conferência).
    if (!msg || !doc || !conn_ || stage_ != Stage::Ready || stroke_batch_ref_ != 0) {
        return;
    }
    const Layer* layer = doc->FindLayerById(msg->layer_id);
    if (!layer || layer->Type() != LayerType::Raster || layer->IsLinework()) {
        return;
    }
    if (ComputeLayerCrc32(*layer) != msg->crc32) {
        conn_->Send(MsgType::ResyncRequest, Encode(ResyncRequestMsg{msg->layer_id}));
    }
}

} // namespace Draw::Coop
