// CoopClient: C4 (DELTA_SUBMIT com CAS, UNDO_REQUEST, verificacao de checksum e Espectador).
// Separado de coop_client_edit.cpp (teto G5).

#include "coop_client.hpp"
#include "coop_c4_messages.hpp"
#include "coop_tiles.hpp"

#include <algorithm>
#include <utility>

namespace Draw::Coop {

namespace {
constexpr double kNanosPerMs = 1e6;
}  // namespace

bool CoopClient::IsSpectator() const {
    return replica_ && replica_->IsSpectator();
}

bool CoopClient::CanUndoInSession() const {
    return SessionAlive() && !replica_->IsSpectator() && replica_->HasOwnUndo();
}

bool CoopClient::RequestUndo() {
    if (!SessionAlive() || replica_->IsSpectator() || !replica_->AskUndo()) {
        return false;
    }
    SendReadyHistoryRequests();
    return true;
}

bool CoopClient::CanRedoInSession() const {
    return SessionAlive() && !replica_->IsSpectator() && replica_->HasOwnRedo();
}

bool CoopClient::RequestRedo() {
    if (!SessionAlive() || replica_->IsSpectator() || !replica_->AskRedo()) {
        return false;
    }
    SendReadyHistoryRequests();
    return true;
}

// F39d: o gesto inteiro (todas as camadas dele), um pedido por commit. A volta também é um gesto só.
void CoopClient::SendReadyHistoryRequests() {
    if (!SessionAlive()) {
        return;
    }
    while (const auto ready = replica_->TakeReadyRequest()) {
        const bool undo = ready->kind == CoopHistoryRequests::Kind::Undo;
        MarkAction();
        for (size_t i = 0; i < ready->unit.seqs.size(); ++i) {
            const uint32_t ref = ++next_ref_;
            const uint64_t seq = ready->unit.seqs[i];
            replica_->TagRequest(ref, i > 0, *ready, seq);
            SendReliable(undo ? MsgType::UndoRequest : MsgType::RedoRequest,
                         undo ? Encode(UndoRequestMsg{ref, seq}) : Encode(RedoRequestMsg{ref, seq}));
        }
    }
}

SessionHistory CoopClient::OwnHistory() const {
    return replica_ ? replica_->OwnHistory() : SessionHistory{};
}

void CoopClient::SubmitDelta(int32_t layer_id, const TileList& tiles, const OldTiles& old_tiles,
                             bool join_previous, const MaskChange& mask) {
    const auto doc = Document();
    if (!SessionAlive() || !doc || (tiles.empty() && !mask.Any())) {
        return;
    }
    const Layer* layer = FindPlaneLayer(std::as_const(*doc), layer_id);
    if (!layer || !HoldsTiles(*layer, layer_id)) {
        return;
    }
    DeltaSubmitMsg msg;
    msg.client_ref = ++next_ref_;
    replica_->TagUndoRef(msg.client_ref, join_previous, {TakeEditName(kEditStepName), LayerOfPlane(layer_id)});
    MarkAction();
    msg.layer_id = layer_id;
    msg.mask = mask;
    const SparseGrid& grid = PlaneGrid(*layer, layer_id);
    size_t bytes = kDeltaHeaderBytes;
    std::vector<DeltaTileEntry> entries(tiles.size());
    const int count = static_cast<int>(tiles.size());
    #pragma omp parallel for schedule(dynamic, 1) num_threads(EncodeThreads()) if(count >= kParallelEncodeMinTiles)
    for (int i = 0; i < count; ++i) {
        const auto [tx, ty] = tiles[static_cast<size_t>(i)];
        DeltaTileEntry& entry = entries[static_cast<size_t>(i)];
        entry.tx = tx;
        entry.ty = ty;
        entry.base_version = replica_->TileVersion(layer_id, tx, ty);
        EncodeSmallestPixels(grid.GetTile(tx, ty), replica_->DeltaBase(layer_id, tx, ty, old_tiles), entry.encoding,
                             entry.data, entry.content_crc);
    }
    replica_->RememberPending(msg.client_ref, layer_id, old_tiles, mask);
    for (DeltaTileEntry& entry : entries) {
        ++(entry.encoding == TileEncoding::ZlibXor ? delta_counters_.diff_tiles : delta_counters_.full_tiles);
        delta_counters_.pixel_bytes += entry.data.size();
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

uint64_t CoopClient::EditStamp() const {
    return replica_ ? replica_->LastSeq() : 0;
}

MoveSent CoopClient::SubmitMove(const MoveBase& base, PlaneMove move) {
    MoveSent sent;
    const auto doc = Document();
    if (!SessionAlive() || !doc || !move.Any()) {
        return sent;
    }
    const std::string name = TakeEditName(kEditStepName);
    const int32_t cols = (doc->Width() + Tile::SIZE - 1) / Tile::SIZE;
    const int32_t rows = (doc->Height() + Tile::SIZE - 1) / Tile::SIZE;
    MoveSubmitMsg msg;
    msg.client_ref = next_ref_ + 1;
    msg.move = move;
    for (const auto& [plane, before] : base.planes) {
        Layer* layer = FindPlaneLayer(*doc, plane);
        const bool there = layer && HoldsTiles(*layer, plane) && (!IsMaskPlane(plane) || layer->HasMask());
        // Com tinta de outro no meio do arraste, o que está na tela não é mais o de antes deslocado.
        if (!there || replica_->WrittenSince(plane, base.stamp) || msg.planes.size() >= kMaxMovePlanes) {
            sent.as_tiles.push_back(plane);
            continue;
        }
        const ShiftResult shift = ClipShifted(before, PlaneGrid(*layer, plane), cols, rows);
        if (shift.changed.empty()) {
            continue;
        }
        OldTiles old_tiles(before.Tiles().begin(), before.Tiles().end());
        for (const auto& [tx, ty] : shift.changed) {
            old_tiles.emplace(SparseGrid::MakeKey(tx, ty), nullptr);   // posições novas
        }
        const uint32_t ref = ++next_ref_;
        replica_->TagUndoRef(ref, sent.any, {name, LayerOfPlane(plane)});
        replica_->RememberPending(ref, plane, old_tiles);
        msg.planes.push_back(plane);
        sent.any = true;
    }
    if (sent.any) {
        MarkAction();
        SendReliable(MsgType::MoveSubmit, Encode(msg));
    }
    return sent;
}

bool CoopClient::HasTimeForChecksum() {
    if (checksum_clock_.isValid()) {
        const double paid = static_cast<double>(checksum_clock_.nsecsElapsed()) / kNanosPerMs * kChecksumTimeShare;
        checksum_debt_ms_ = std::max(0.0, checksum_debt_ms_ - paid);
    }
    checksum_clock_.start();
    return checksum_debt_ms_ < kMaxChecksumDebtMs;
}

void CoopClient::HandleLayerChecksum(const Frame& frame) {
    const auto msg = DecodeLayerChecksum(frame.payload);
    const auto doc = Document();
    // Pedido efêmero: só com conexão (fora dela, o próximo checksum repete a conferência).
    if (!msg || !doc || !conn_ || stage_ != Stage::Ready || stroke_batch_ref_ != 0) {
        return;
    }
    const Layer* layer = FindPlaneLayer(std::as_const(*doc), msg->layer_id);
    if (!layer || !HoldsTiles(*layer, msg->layer_id)) {
        return;
    }
    if (replica_->HasPendingOn(msg->layer_id)) {
        return;   // a camada daqui tem tinta que o Host ainda não contou: não dá para comparar
    }
    if (!HasTimeForChecksum()) {
        return;
    }
    QElapsedTimer spent;
    spent.start();
    const uint32_t crc = ComputePlaneCrc32(*layer, msg->layer_id);
    checksum_debt_ms_ += static_cast<double>(spent.nsecsElapsed()) / kNanosPerMs;
    if (crc != msg->crc32) {
        ++checksum_resync_requests_;
        conn_->Send(MsgType::ResyncRequest, Encode(ResyncRequestMsg{msg->layer_id, {}}));
    }
}

} // namespace Draw::Coop
