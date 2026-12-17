// CoopHost: edicao do documento (F14/C2, ficha 16 §6/§6b). Separado de coop_host.cpp (teto G5).

#include "coop_host.hpp"
#include "coop_tiles.hpp"

namespace Draw::Coop {

namespace {
constexpr size_t kMaxCachedTips = 64;
} // namespace

RoomMode CoopHost::Mode() const noexcept {
    return authority_ ? authority_->Mode() : config_.mode;
}

bool CoopHost::CanEditLayer(int32_t layer_id) const {
    return authority_ && authority_->CanEdit(kHostPeerId, layer_id);
}

uint16_t CoopHost::OwnerOf(int32_t layer_id) const {
    return authority_ ? authority_->OwnerOf(layer_id) : kHostPeerId;
}

uint32_t CoopHost::BeginLocalStroke(int32_t layer_id, const BrushParams& params, Color32 color,
                                    const StrokePoint& first, const StrokeCopies& copies) {
    // O anfitriao pinta direto no documento oficial; repassa a previa aos convidados prontos (C2b).
    const uint32_t ref = ++next_local_ref_;
    if (authority_) {
        local_stroke_base_ = authority_->BaseNow();
        StrokeBeginMsg begin{ref, layer_id, params, color, 0, kHostPeerId};
        begin.copies = copies;
        Broadcast(MsgType::StrokeBegin, Encode(begin), kHostPeerId);
        Broadcast(MsgType::StrokePoints, Encode(StrokePointsMsg{ref, {first}, kHostPeerId}),
                  kHostPeerId);
    }
    return ref;
}

void CoopHost::AddLocalPoint(uint32_t client_ref, const StrokePoint& point) {
    if (authority_ && client_ref != 0) {
        Broadcast(MsgType::StrokePoints, Encode(StrokePointsMsg{client_ref, {point}, kHostPeerId}),
                  kHostPeerId);
    }
}

void CoopHost::TrackLocalStroke(uint32_t /*client_ref*/, int32_t layer_id, const OldTiles* live_old_tiles) {
    if (authority_) {
        authority_->SetHostLiveStroke(layer_id, live_old_tiles);
    }
}

void CoopHost::EndLocalStroke(uint32_t client_ref, int32_t layer_id, const OldTiles& old_tiles) {
    if (authority_) {
        authority_->SetHostLiveStroke(-1, nullptr);
    }
    if (!authority_ || !config_.document->FindLayerById(layer_id)) {
        return;
    }
    Broadcast(MsgType::StrokeEnd, Encode(StrokeEndMsg{client_ref, kHostPeerId}), kHostPeerId);
    TileList tiles;
    tiles.reserve(old_tiles.size());
    for (const auto& [key, tile] : old_tiles) {
        tiles.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
    }
    const CommitResult commit =
        authority_->CommitLocal(layer_id, tiles, &old_tiles, CommitKind::Stroke, &local_stroke_base_);
    RecordHostUndo(commit);
    BroadcastCommit(commit);
}

void CoopHost::RequestAddLayer(const std::string& name, int32_t above_layer_id, LayerType type) {
    if (!authority_) {
        return;
    }
    std::optional<RejectedReason> rejection;
    const LayerOpRequestMsg request{++next_local_ref_, LayerOpKind::Add, name, above_layer_id, type};
    const auto op = authority_->AddLayer(kHostPeerId, request, rejection);
    if (!op) {
        emit editRejected(DescribeRejected(rejection.value_or(RejectedReason::Invalid)));
        return;
    }
    BroadcastEdit(MsgType::LayerOp, Encode(*op));
    PublishLayerTree();   // pasta-mae da camada nova (LAYER_OP so cria na raiz)
    emit layersChanged(op->layer_id);   // o proprio anfitriao criou: vira a camada ativa
    emit ownersChanged();
}

void CoopHost::SetRoomMode(RoomMode mode) {
    if (!authority_ || authority_->Mode() == mode) {
        return;
    }
    authority_->SetMode(mode);
    BroadcastEdit(MsgType::RoomSettings, Encode(RoomSettingsMsg{mode}));
    emit roomModeChanged(static_cast<int>(mode));
}

bool CoopHost::TransferLayer(int32_t layer_id, uint16_t new_owner) {
    if (!authority_ || !authority_->Transfer(layer_id, new_owner)) {
        return false;
    }
    BroadcastLayerOwner(layer_id);
    emit ownersChanged();
    return true;
}

bool CoopHost::HandleEditFrame(Peer& peer, const Frame& frame) {
    const bool is_edit = frame.type == MsgType::StrokeBegin || frame.type == MsgType::StrokePoints ||
                         frame.type == MsgType::StrokeEnd || frame.type == MsgType::LayerOpRequest ||
                         frame.type == MsgType::LayerEditRequest ||
                         frame.type == MsgType::LineworkOpRequest ||
                         frame.type == MsgType::CustomTipData ||
                         frame.type == MsgType::DeltaSubmit ||
                         frame.type == MsgType::UndoRequest ||
                         frame.type == MsgType::RedoRequest ||
                         frame.type == MsgType::ResyncRequest;
    if (!is_edit) {
        return false;
    }
    if (!authority_ || peer.stage != Stage::Ready) {
        return true;   // sala sem documento (C1) ou peer ainda entrando: ignora sem derrubar
    }
    switch (frame.type) {
        case MsgType::StrokeBegin:
            HandleStrokeBegin(peer, frame);
            break;
        case MsgType::StrokePoints:
            HandleStrokePoints(peer, frame);
            break;
        case MsgType::StrokeEnd:
            HandleStrokeEnd(peer, frame);
            break;
        case MsgType::CustomTipData:
            HandleCustomTipData(peer, frame);
            break;
        case MsgType::LayerEditRequest:
            HandleLayerEditRequest(peer, frame);
            break;
        case MsgType::LineworkOpRequest:
            HandleLineworkOpRequest(peer, frame);
            break;
        case MsgType::DeltaSubmit:
            HandleDeltaSubmit(peer, frame);
            break;
        case MsgType::UndoRequest:
            HandleUndoRequest(peer, frame);
            break;
        case MsgType::RedoRequest:
            HandleRedoRequest(peer, frame);
            break;
        case MsgType::ResyncRequest:
            HandleResyncRequest(peer, frame);
            break;
        default:
            HandleLayerOpRequest(peer, frame);
            break;
    }
    return true;
}

void CoopHost::HandleCustomTipData(Peer& peer, const Frame& frame) {
    const auto msg = DecodeCustomTipData(frame.payload);
    if (!msg) {
        Reject(peer, RejectReason::ProtocolError, "ponta customizada invalida");
        return;
    }
    BrushTipPtr tip = DecodeBrushTip(*msg);
    if (!tip) {
        Reject(peer, RejectReason::ProtocolError, "ponta customizada corrompida");
        return;
    }
    if (tip_cache_.find(msg->tip_hash) == tip_cache_.end()) {
        if (tip_cache_.size() >= kMaxCachedTips && !tip_cache_order_.empty()) {
            tip_cache_.erase(tip_cache_order_.front());
            tip_cache_order_.pop_front();
        }
        tip_cache_.emplace(msg->tip_hash, std::move(tip));
        tip_cache_order_.push_back(msg->tip_hash);
    }
}

void CoopHost::HandleStrokeBegin(Peer& peer, const Frame& frame) {
    auto begin = DecodeStrokeBegin(frame.payload);
    if (!begin) {
        Reject(peer, RejectReason::ProtocolError, "traco invalido");
        return;
    }
    if (IsRepeatedRequest(peer, begin->client_ref)) {
        return;   // o mesmo traço de novo: os pontos e o fim dele não acham traço aberto
    }
    if (begin->custom_tip_hash != 0) {
        const auto it = tip_cache_.find(begin->custom_tip_hash);
        if (it == tip_cache_.end()) {
            SendRejected(peer, begin->client_ref, RejectedReason::Invalid);
            return;
        }
        begin->params.custom_tip = it->second;
    }
    for (uint64_t hash : begin->frame_hashes) {
        const auto it = tip_cache_.find(hash);
        if (it == tip_cache_.end()) {
            SendRejected(peer, begin->client_ref, RejectedReason::Invalid);
            return;
        }
        begin->params.tip_frames.push_back(it->second);
    }
    if (begin->texture_hash != 0) {
        const auto it = tip_cache_.find(begin->texture_hash);
        if (it == tip_cache_.end()) {
            SendRejected(peer, begin->client_ref, RejectedReason::Invalid);
            return;
        }
        begin->params.texture = it->second;
    }
    const auto rejection = authority_->BeginRemoteStroke(peer.info.peer_id, *begin);
    if (rejection) {
        SendRejected(peer, begin->client_ref, *rejection);
        return;
    }
    begin->author = peer.info.peer_id;   // nunca confiar no id declarado pelo cliente
    Broadcast(MsgType::StrokeBegin, Encode(*begin), peer.info.peer_id);
    const Color32 c = begin->color;
    const quint32 rgba = (static_cast<quint32>(c.r) << 24) | (static_cast<quint32>(c.g) << 16) |
                         (static_cast<quint32>(c.b) << 8) | static_cast<quint32>(c.a);
    emit remoteStrokeBegan(begin->author, begin->client_ref, begin->layer_id, begin->params.size,
                           rgba, StrokePaintMode(begin->params.mode, c) == BrushPaintMode::Eraser,
                           begin->copies);
}

void CoopHost::HandleStrokePoints(Peer& peer, const Frame& frame) {
    auto points = DecodeStrokePoints(frame.payload);
    if (!points) {
        Reject(peer, RejectReason::ProtocolError, "pontos invalidos");
        return;
    }
    if (!authority_->HasRemoteStroke(peer.info.peer_id)) {
        return;   // traco recusado no BEGIN: o resto e descartado
    }
    ++stroke_point_frames_;
    stroke_points_ += points->points.size();
    const TileList dirty = authority_->AddRemotePoints(peer.info.peer_id, *points);
    if (!dirty.empty()) {
        // A tela do anfitriao mostra o traco do convidado enquanto ele pinta.
        emit tilesChanged(authority_->RemoteStrokeLayer(peer.info.peer_id), dirty);
    }
    points->author = peer.info.peer_id;
    Broadcast(MsgType::StrokePoints, Encode(*points), peer.info.peer_id);
    if (!points->points.empty()) {
        emit remoteStrokePoints(points->author, points->client_ref, points->points);
    }
}

void CoopHost::HandleStrokeEnd(Peer& peer, const Frame& frame) {
    auto end = DecodeStrokeEnd(frame.payload);
    if (!end) {
        Reject(peer, RejectReason::ProtocolError, "fim de traco invalido");
        return;
    }
    end->author = peer.info.peer_id;
    Broadcast(MsgType::StrokeEnd, Encode(*end), peer.info.peer_id);
    emit remoteStrokeEnded(end->author, end->client_ref);
    const auto commit = authority_->EndRemoteStroke(peer.info.peer_id, end->client_ref);
    if (commit) {
        BroadcastCommit(*commit);
    }
}

void CoopHost::HandleLayerOpRequest(Peer& peer, const Frame& frame) {
    const auto request = DecodeLayerOpRequest(frame.payload);
    if (!request) {
        Reject(peer, RejectReason::ProtocolError, "pedido de camada invalido");
        return;
    }
    if (IsRepeatedRequest(peer, request->client_ref)) {
        return;
    }
    std::optional<RejectedReason> rejection;
    if (request->op == LayerOpKind::MergeDown) {
        ExecuteMergeDown(peer.info.peer_id, request->client_ref, request->above_layer_id, rejection);
    } else if (request->op == LayerOpKind::Duplicate) {
        ExecuteDuplicate(peer.info.peer_id, request->client_ref, request->above_layer_id, rejection);
    } else if (request->op == LayerOpKind::MergeVisible || request->op == LayerOpKind::Flatten) {
        ExecuteMergeShown(peer.info.peer_id, request->client_ref, request->op == LayerOpKind::Flatten, rejection);
    } else if (const auto op = authority_->AddLayer(peer.info.peer_id, *request, rejection)) {
        BroadcastEdit(MsgType::LayerOp, Encode(*op));
        PublishLayerTree();
        emit layersChanged(-1);
        emit ownersChanged();
    }
    if (rejection) {
        SendRejected(peer, request->client_ref, *rejection);
    }
}

void CoopHost::BroadcastCommit(const CommitResult& commit) {
    // Codifica cada tile UMA vez e envia a todos (inclusive ao autor: o resultado oficial vence).
    std::vector<Bytes> frames;
    frames.reserve(commit.tiles.size());
    const Layer* layer = config_.document->FindLayerById(commit.header.layer_id);
    for (size_t i = 0; i < commit.tiles.size(); ++i) {
        CommitTileMsg msg;
        msg.seq = commit.header.seq;
        msg.tx = commit.tiles[i].first;
        msg.ty = commit.tiles[i].second;
        msg.version = commit.versions[i];
        // Só a diferença, quando o commit traz o conteúdo de antes que todos têm (protocolo 9).
        const Tile* previous = i < commit.previous.size() ? commit.previous[i].get() : nullptr;
        EncodeCommitPixels(layer ? layer->Grid().GetTile(msg.tx, msg.ty) : nullptr, previous, msg);
        EncodeTilePayload(layer ? layer->WetGrid().GetTile(msg.tx, msg.ty) : nullptr, msg.wet_encoding,
                          msg.wet_data);
        commit_counters_.pixel_bytes += msg.data.size();
        ++(msg.encoding == TileEncoding::ZlibXor ? commit_counters_.diff_tiles : commit_counters_.full_tiles);
        frames.push_back(Encode(msg));
    }
    BroadcastEdit(MsgType::Commit, Encode(commit.header));
    for (const Bytes& f : frames) {
        BroadcastEdit(MsgType::CommitTile, f);
    }
    if (commit.header.kind == CommitKind::Stroke && commit.header.author != kHostPeerId) {
        emit remoteStrokeCommitted(commit.header.author, commit.header.client_ref);
    }
    // Filas de undo/redo do ANFITRIAO: so os commits dele entram (os de convidados ficam
    // na CoopReplica de cada um). BroadcastCommit e o ponto unico por onde todos passam.
    if (commit.header.author == kHostPeerId) {
        if (commit.header.kind == CommitKind::Undo) {
            RecordHostRedo(commit);
        } else if (commit.header.kind == CommitKind::Redo) {
            RecordHostUndo(commit);
        }
    }
    emit tilesChanged(commit.header.layer_id, commit.tiles);
}

void CoopHost::BroadcastLayerOwner(int32_t layer_id) {
    BroadcastEdit(MsgType::LayerOwner, Encode(LayerOwnerMsg{layer_id, authority_->OwnerOf(layer_id)}));
}

void CoopHost::OnPeerLeftDocument(uint16_t peer_id) {
    if (!authority_) {
        return;
    }
    const CoopAuthority::PeerLeftResult left = authority_->PeerLeft(peer_id);
    if (left.flushed) {
        BroadcastCommit(*left.flushed);
    }
    for (int32_t layer_id : left.transferred_layers) {
        BroadcastLayerOwner(layer_id);
    }
    if (!left.transferred_layers.empty()) {
        emit ownersChanged();
    }
}

void CoopHost::SendRejected(Peer& peer, uint32_t client_ref, RejectedReason reason) {
    SendReliable(peer, MsgType::Rejected, Encode(RejectedMsg{client_ref, reason, {}}));
}

void CoopHost::BroadcastEdit(MsgType type, const Bytes& payload) {
    // Um quadro, um buffer: nem os peers prontos nem os que estao entrando reencodificam. Toda
    // edição é do fluxo confiável (F35): fica na fila de cada participante até ele confirmar.
    const SharedFrame frame = std::make_shared<const Bytes>(EncodeFrame(type, payload));
    for (auto& [key, peer] : peers_) {
        if (peer.final_close) {
            continue;
        }
        if (peer.stage == Stage::AwaitReady && peer.snapshot) {
            // Entrando: a edicao e POSTERIOR a copia do documento. Vai depois do snapshot, em
            // ordem — no meio dos pedacos o convidado a recusaria (ainda sem documento).
            peer.snapshot->queued_edits.push_back(frame);
        } else if (peer.stage == Stage::Ready || peer.stage == Stage::AwaitReady) {
            // Também para uma conexão já fechando: se ele cair, a edição o espera na fila.
            SendReliable(peer, frame);
        }
    }
    for (auto& [peer_id, suspended] : suspended_) {
        if (suspended.was_ready) {
            (void)suspended.link.outbox.Push(frame);
        }
    }
}

} // namespace Draw::Coop
