// CoopHost: C4 (DELTA_SUBMIT com CAS, UNDO_REQUEST, checksum periodico, resync e Espectador).
// Separado de coop_host_edit.cpp (teto G5).

#include "coop_host.hpp"
#include "coop_c4_messages.hpp"
#include "coop_tiles.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace Draw::Coop {

namespace {

// Grade de ladrilhos da folha: o que não couber nela é delírio do convidado.
std::pair<int32_t, int32_t> SheetTileGrid(const Canvas& document) {
    return {(document.Width() + Tile::SIZE - 1) / Tile::SIZE,
            (document.Height() + Tile::SIZE - 1) / Tile::SIZE};
}

} // namespace

void CoopHost::StartChecksumTimer() {
    connect(&checksum_timer_, &QTimer::timeout, this, &CoopHost::PublishLayerChecksums);
    checksum_timer_.setInterval(config_.timeouts.layer_checksum_ms);
    checksum_timer_.start();
}

void CoopHost::PublishLayerChecksums() {
    if (!authority_ || !config_.document || config_.document->LayerCount() == 0) {
        return;
    }
    bool any_ready = false;
    for (const auto& [key, peer] : peers_) {
        if (peer.stage == Stage::Ready) {
            any_ready = true;
            break;
        }
    }
    if (!any_ready) {
        return;
    }
    const size_t count = config_.document->LayerCount();
    for (size_t attempt = 0; attempt < count; ++attempt) {
        const size_t idx = (next_checksum_layer_ + attempt) % count;
        const Layer* layer = config_.document->GetLayer(idx);
        // Com um traço aberto na camada, o documento daqui tem tinta que ninguém recebeu ainda: o
        // checksum não bateria em ninguém e todos pediriam a camada inteira.
        const bool pixels = layer && HoldsTiles(*layer, layer->Id());
        if (layer && (pixels || layer->HasMask()) && !authority_->HasOpenStroke(layer->Id())) {
            next_checksum_layer_ = (idx + 1) % count;
            if (pixels) {
                const uint32_t crc = ComputeLayerCrc32(*layer);
                Broadcast(MsgType::LayerChecksum, Encode(LayerChecksumMsg{layer->Id(), crc}), kHostPeerId);
            }
            const int32_t mask = MaskPlaneOf(layer->Id());
            if (layer->HasMask() && !authority_->HasOpenStroke(mask)) {
                Broadcast(MsgType::LayerChecksum, Encode(LayerChecksumMsg{mask, ComputePlaneCrc32(*layer, mask)}),
                          kHostPeerId);
            }
            return;
        }
    }
}

void CoopHost::SetPeerSpectator(uint16_t peer_id, bool spectator) {
    if (!authority_ || peer_id == kHostPeerId) {
        return;
    }
    for (auto& [key, peer] : peers_) {
        if (peer.info.peer_id == peer_id) {
            peer.info.role = spectator ? PeerRole::Spectator : PeerRole::Painter;
            authority_->SetSpectator(peer_id, spectator);
            Broadcast(MsgType::PeerJoined, Encode(peer.info), kHostPeerId, /*include_joining=*/true);
            emit peersChanged();
            return;
        }
    }
}

void CoopHost::RecordHostUndo(const CommitResult& commit) {
    const CommitKind kind = commit.header.kind;
    const bool empty = commit.tiles.empty() && commit.header.mask_state == MaskState::Unchanged;
    if ((kind != CommitKind::Stroke && kind != CommitKind::Delta && kind != CommitKind::Redo) || empty) {
        return;
    }
    host_undo_.AddDirect(commit.header.seq, host_join_next_, host_step_.name, host_step_.layer_id);
}

void CoopHost::RecordHostRedo(const CommitResult& commit) {
    const bool empty = commit.tiles.empty() && commit.header.mask_state == MaskState::Unchanged;
    if (commit.header.kind != CommitKind::Undo || empty) {
        return;
    }
    host_redo_.AddDirect(commit.header.seq, host_join_next_, host_step_.name, host_step_.layer_id);
}

SessionHistory CoopHost::OwnHistory() const {
    return {host_undo_.Steps(), host_redo_.Steps()};
}

bool CoopHost::CanUndoInSession() const {
    return authority_ && !host_undo_.Empty();
}

bool CoopHost::CanRedoInSession() const {
    return authority_ && !host_redo_.Empty();
}

// F39d: desfaz o último gesto inteiro do anfitrião; os desfazeres viram um gesto só de refazer.
bool CoopHost::RequestUndo() {
    if (!authority_ || host_undo_.Empty()) {
        return false;
    }
    host_step_ = host_undo_.LastStep();
    const std::vector<uint64_t> seqs = host_undo_.PopLast();
    bool any_applied = false;
    std::optional<RejectedReason> last_rejection;
    for (const uint64_t seq : seqs) {
        std::optional<RejectedReason> rejection;
        const auto commit =
            authority_->ApplyUndoRequest(kHostPeerId, UndoRequestMsg{++next_local_ref_, seq}, rejection);
        if (!commit) {
            last_rejection = rejection.value_or(RejectedReason::Conflict);
            continue;
        }
        host_join_next_ = any_applied;
        BroadcastCommit(*commit);
        host_join_next_ = false;
        any_applied = true;
    }
    if (last_rejection) {
        emit editRejected(DescribeRejected(*last_rejection));
    }
    return true;
}

bool CoopHost::RequestRedo() {
    if (!authority_ || host_redo_.Empty()) {
        return false;
    }
    host_step_ = host_redo_.LastStep();
    const std::vector<uint64_t> seqs = host_redo_.PopLast();
    bool any_applied = false;
    std::optional<RejectedReason> last_rejection;
    for (const uint64_t seq : seqs) {
        std::optional<RejectedReason> rejection;
        const auto commit =
            authority_->ApplyRedoRequest(kHostPeerId, RedoRequestMsg{++next_local_ref_, seq}, rejection);
        if (!commit) {
            last_rejection = rejection.value_or(RejectedReason::Conflict);
            continue;
        }
        host_join_next_ = any_applied;
        BroadcastCommit(*commit);
        host_join_next_ = false;
        any_applied = true;
    }
    if (last_rejection) {
        emit editRejected(DescribeRejected(*last_rejection));
    }
    return true;
}

void CoopHost::SubmitDelta(int32_t layer_id, const TileList& tiles, const OldTiles& old_tiles,
                           bool join_previous, const MaskChange& mask) {
    if (!authority_ || !config_.document || !FindPlaneLayer(*config_.document, layer_id) ||
        (tiles.empty() && !mask.Any())) {
        return;
    }
    // `old_tiles` é de quando a ferramenta começou. Se outro mexeu no ladrilho depois, a diferença não fecha no
    // CRC de quem recebe, que pede só esse ladrilho.
    const StrokeBase base = authority_->BaseNow();
    const CommitResult commit = authority_->CommitLocal(layer_id, tiles, &old_tiles, CommitKind::Delta, &base, mask);
    host_join_next_ = join_previous;
    host_step_ = {TakeEditName(kEditStepName), LayerOfPlane(layer_id)};
    RecordHostUndo(commit);
    host_join_next_ = false;
    BroadcastCommit(commit);
}

void CoopHost::SendTileSubsetToPeer(Peer& peer, int32_t layer_id, const TileList& tiles) {
    if (!authority_ || !config_.document || !peer.conn || tiles.empty()) {
        return;
    }
    const Layer* layer = FindPlaneLayer(std::as_const(*config_.document), layer_id);
    if (!layer) {
        return;
    }
    authority_->NoteDocumentSent();   // ladrilhos avulsos também vão com os traços abertos
    const uint64_t seq = authority_->NextSeq();
    CommitMsg header;
    header.seq = seq;
    header.author = kHostPeerId;
    header.client_ref = 0;
    header.kind = CommitKind::Delta;
    header.layer_id = layer_id;
    header.tile_count = static_cast<uint32_t>(tiles.size());
    header.wet_clock = config_.document->WetClock();
    const bool on_mask = IsMaskPlane(layer_id);
    header.mask_state = on_mask ? MaskStateOf(*layer) : MaskState::Unchanged;
    SendReliable(peer, MsgType::Commit, Encode(header));
    for (const auto& [tx, ty] : tiles) {
        CommitTileMsg msg;
        msg.seq = seq;
        msg.layer_id = layer_id;
        msg.tx = tx;
        msg.ty = ty;
        msg.version = authority_->TileVersion(layer_id, tx, ty);
        EncodeTilePayload(PlaneGrid(*layer, layer_id).GetTile(tx, ty), msg.encoding, msg.data);
        EncodeTilePayload(on_mask ? nullptr : layer->WetGrid().GetTile(tx, ty), msg.wet_encoding, msg.wet_data);
        SendReliable(peer, MsgType::CommitTile, Encode(msg));
    }
}

void CoopHost::HandleDeltaSubmit(Peer& peer, const Frame& frame) {
    auto decoded = DecodeDeltaSubmit(frame.payload);
    if (!decoded) {
        Reject(peer, RejectReason::ProtocolError, "delta invalido");
        return;
    }
    // Junta as partes num VALOR local, nao num std::optional ja engajado: atribuir
    // `msg = std::move(partial)` fazia o optional destruir o valor antigo durante o
    // move-assign, e o GCC/MinGW em -O3 nao provava que o vector desse valor estava
    // inicializado (-Wmaybe-uninitialized). Aqui so ha construcao por move.
    DeltaSubmitMsg combined = std::move(*decoded);
    // Só o começo de um delta é um pedido novo; as partes seguintes continuam o mesmo.
    if (!peer.link.partial_delta && IsRepeatedRequest(peer, combined.client_ref)) {
        return;
    }
    const auto [cols, rows] = SheetTileGrid(*config_.document);
    const size_t sheet_tiles = static_cast<size_t>(cols) * static_cast<size_t>(rows);
    if (combined.tiles.size() > sheet_tiles) {
        Reject(peer, RejectReason::ProtocolError, "partes de delta incoerentes");
        return;
    }
    if (peer.link.partial_delta) {
        DeltaSubmitMsg& partial = *peer.link.partial_delta;
        if (partial.client_ref != combined.client_ref || partial.layer_id != combined.layer_id ||
            partial.tiles.size() + combined.tiles.size() > kMaxDeltaTilesPerMsg ||
            partial.tiles.size() + combined.tiles.size() > sheet_tiles) {
            Reject(peer, RejectReason::ProtocolError, "partes de delta incoerentes");
            return;
        }
        // Partes anteriores primeiro, parte atual depois (ordem de chegada).
        partial.tiles.insert(partial.tiles.end(), std::make_move_iterator(combined.tiles.begin()),
                             std::make_move_iterator(combined.tiles.end()));
        partial.more = combined.more;
        combined = std::move(partial);
        peer.link.partial_delta.reset();
    }
    if (combined.more) {
        // partial_delta esta vazio aqui (reset() acima ou nunca preenchido): aloca no heap,
        // sem reaproveitar storage inline de um optional engajado.
        peer.link.partial_delta = std::make_unique<DeltaSubmitMsg>(std::move(combined));
        return;
    }
    std::optional<RejectedReason> rejection;
    TileList conflict_tiles;
    const auto commit =
        authority_->ApplyDeltaSubmit(peer.info.peer_id, combined, rejection, conflict_tiles);
    if (commit) {
        BroadcastCommit(*commit);
        return;
    }
    SendRejected(peer, combined.client_ref, rejection.value_or(RejectedReason::Invalid));
    if (rejection == RejectedReason::Conflict && !conflict_tiles.empty()) {
        SendTileSubsetToPeer(peer, combined.layer_id, conflict_tiles);
    }
}

void CoopHost::HandleUndoRequest(Peer& peer, const Frame& frame) {
    const auto msg = DecodeUndoRequest(frame.payload);
    if (!msg) {
        Reject(peer, RejectReason::ProtocolError, "pedido de desfazer invalido");
        return;
    }
    if (IsRepeatedRequest(peer, msg->client_ref)) {
        return;
    }
    std::optional<RejectedReason> rejection;
    const auto commit = authority_->ApplyUndoRequest(peer.info.peer_id, *msg, rejection);
    if (commit) {
        BroadcastCommit(*commit);
        return;
    }
    SendRejected(peer, msg->client_ref, rejection.value_or(RejectedReason::Conflict));
}

void CoopHost::HandleRedoRequest(Peer& peer, const Frame& frame) {
    const auto msg = DecodeRedoRequest(frame.payload);
    if (!msg) {
        Reject(peer, RejectReason::ProtocolError, "pedido de refazer invalido");
        return;
    }
    if (IsRepeatedRequest(peer, msg->client_ref)) {
        return;
    }
    std::optional<RejectedReason> rejection;
    const auto commit = authority_->ApplyRedoRequest(peer.info.peer_id, *msg, rejection);
    if (commit) {
        BroadcastCommit(*commit);
        return;
    }
    SendRejected(peer, msg->client_ref, rejection.value_or(RejectedReason::Conflict));
}

void CoopHost::HandleResyncRequest(Peer& peer, const Frame& frame) {
    const auto msg = DecodeResyncRequest(frame.payload);
    if (!msg || !config_.document) {
        Reject(peer, RejectReason::ProtocolError, "pedido de resync invalido");
        return;
    }
    if (!msg->tiles.empty()) {
        // O convidado pode pedir o mesmo ladrilho até a tinta secar: fora da folha e repetido
        // somem antes do envio. Sem intervalo mínimo: é assim que a sala se cura quando um
        // ladrilho não bate, e o excesso de pedidos o anfitrião segura aqui.
        const Layer* asked = FindPlaneLayer(std::as_const(*config_.document), msg->layer_id);
        if (!asked || !HoldsTiles(*asked, msg->layer_id)) {
            return;
        }
        const auto [cols, rows] = SheetTileGrid(*config_.document);
        TileList tiles = msg->tiles;
        tiles.erase(std::remove_if(tiles.begin(), tiles.end(),
                                   [cols, rows](const TileList::value_type& pos) {
                                       return pos.first < 0 || pos.second < 0 ||
                                              pos.first >= cols || pos.second >= rows;
                                   }),
                    tiles.end());
        std::sort(tiles.begin(), tiles.end());
        tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
        if (!tiles.empty()) {
            SendTileSubsetToPeer(peer, msg->layer_id, tiles);
        }
        return;
    }
    if (peer.last_resync.isValid() && peer.last_resync.elapsed() < kMinResyncIntervalMs) {
        return;
    }
    peer.last_resync.restart();
    const Layer* layer = FindPlaneLayer(std::as_const(*config_.document), msg->layer_id);
    if (!layer || !HoldsTiles(*layer, msg->layer_id)) {
        return;
    }
    // Todas as posicoes do canvas, inclusive as vazias aqui: elas apagam sobras na replica.
    TileList tiles;
    const auto [cols, rows] = SheetTileGrid(*config_.document);
    tiles.reserve(static_cast<size_t>(cols) * static_cast<size_t>(rows));
    for (int32_t ty = 0; ty < rows; ++ty) {
        for (int32_t tx = 0; tx < cols; ++tx) {
            tiles.emplace_back(tx, ty);
        }
    }
    SendTileSubsetToPeer(peer, msg->layer_id, tiles);
}

} // namespace Draw::Coop
