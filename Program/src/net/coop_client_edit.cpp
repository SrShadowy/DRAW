// CoopClient: edicao do documento (F14/C2, ficha 16 §6/§6b). Separado de coop_client.cpp (teto G5).

#include "coop_client.hpp"
#include "coop_authority.hpp"
#include "coop_c4_messages.hpp"
#include "coop_tiles.hpp"
#include "net_text.hpp"

namespace Draw::Coop {

RoomMode CoopClient::Mode() const noexcept {
    return replica_ ? replica_->Mode() : RoomMode::PerLayer;
}

bool CoopClient::CanEditLayer(int32_t layer_id) const {
    return SessionAlive() && replica_->CanEdit(layer_id);
}

uint16_t CoopClient::OwnerOf(int32_t layer_id) const {
    return replica_ ? replica_->OwnerOf(layer_id) : kHostId;
}

void CoopClient::FlushStrokeBatch() {
    stroke_batch_timer_.stop();
    if (SessionAlive() && stroke_batch_ref_ != 0 && !stroke_batch_.empty()) {
        // Limpa ANTES de enviar: SendReliable pode encerrar a sessão (fila cheia sem conexão).
        const StrokePointsMsg points{stroke_batch_ref_, std::move(stroke_batch_)};
        stroke_batch_.clear();
        stroke_batch_ref_ = 0;
        SendReliable(MsgType::StrokePoints, Encode(points));
        return;
    }
    stroke_batch_.clear();
    stroke_batch_ref_ = 0;
}

void CoopClient::DiscardStrokeBatch() {
    stroke_batch_timer_.stop();
    stroke_batch_.clear();
    stroke_batch_ref_ = 0;
}

// A ponta vai uma vez por sessão (o host guarda no cache pelo hash); 0 = não deu para codificar.
uint64_t CoopClient::SendTipOnce(const BrushTip& tip) {
    const uint64_t hash = HashBrushTip(tip);
    if (hash == 0 || !sent_tip_hashes_.insert(hash).second) {
        return hash;
    }
    CustomTipDataMsg tip_msg;
    if (!EncodeBrushTip(tip, tip_msg)) {
        sent_tip_hashes_.erase(hash);
        return 0;
    }
    SendReliable(MsgType::CustomTipData, Encode(tip_msg));
    return hash;
}

uint32_t CoopClient::BeginLocalStroke(int32_t layer_id, const BrushParams& params, Color32 color,
                                      const StrokePoint& first, const StrokeCopies& copies) {
    if (!SessionAlive()) {
        DiscardStrokeBatch();
        return 0;
    }
    FlushStrokeBatch();   // o BEGIN precisa chegar antes de qualquer ponto de outro traco
    const uint32_t ref = ++next_ref_;
    MarkAction();
    open_stroke_ref_ = ref;
    const uint64_t tip_hash = params.custom_tip ? SendTipOnce(*params.custom_tip) : 0;
    StrokeBeginMsg begin{ref, layer_id, params, color, tip_hash, my_id_};
    if (params.tip_frames.size() > 1) {
        for (std::size_t i = 0; i < params.tip_frames.size() && i < kMaxTipFrames; ++i) {
            begin.frame_hashes.push_back(params.tip_frames[i] ? SendTipOnce(*params.tip_frames[i]) : 0);
        }
    }
    begin.texture_hash = params.texture ? SendTipOnce(*params.texture) : 0;
    begin.copies = copies;
    SendReliable(MsgType::StrokeBegin, Encode(begin));
    SendReliable(MsgType::StrokePoints, Encode(StrokePointsMsg{ref, {first}, my_id_}));
    return ref;
}

void CoopClient::AddLocalPoint(uint32_t client_ref, const StrokePoint& point) {
    // Só o traço em andamento recebe pontos (um traço fechado por recarga do documento, não).
    if (!SessionAlive() || client_ref == 0 || client_ref != open_stroke_ref_) {
        return;
    }
    if (config_.timeouts.stroke_batch_ms <= 0) {
        SendReliable(MsgType::StrokePoints, Encode(StrokePointsMsg{client_ref, {point}}));
        return;
    }
    if (stroke_batch_ref_ != 0 && stroke_batch_ref_ != client_ref) {
        FlushStrokeBatch();   // nunca misturar pontos de dois tracos no mesmo quadro
    }
    stroke_batch_ref_ = client_ref;
    stroke_batch_.push_back(point);   // FIFO: tiques do catch-up mantem a ordem exata
    if (stroke_batch_.size() >= kStrokeBatchMaxPoints) {
        FlushStrokeBatch();
    } else if (!stroke_batch_timer_.isActive()) {
        stroke_batch_timer_.start(config_.timeouts.stroke_batch_ms);
    }
}

void CoopClient::TrackLocalStroke(uint32_t client_ref, int32_t layer_id, const OldTiles* live_old_tiles) {
    if (SessionAlive() && client_ref != 0 && client_ref == open_stroke_ref_) {
        replica_->BeginLocalStroke(client_ref, layer_id, live_old_tiles);
    }
}

void CoopClient::EndLocalStroke(uint32_t client_ref, int32_t layer_id, const OldTiles& old_tiles,
                                bool join_previous) {
    if (!SessionAlive() || client_ref == 0 || client_ref != open_stroke_ref_) {
        DiscardStrokeBatch();
        return;
    }
    open_stroke_ref_ = 0;
    replica_->RememberPending(client_ref, layer_id, old_tiles);
    if (rejected_refs_.erase(client_ref) != 0) {
        // O Host ja tinha recusado no BEGIN: os pontos nao tem para onde ir, descarta o lote.
        DiscardStrokeBatch();
        emit tilesChanged(layer_id, replica_->RollbackPending(client_ref));
        return;
    }
    std::string step_name = TakeEditName(kStrokeStepName);
    const Layer* layer = FindPlaneLayer(std::as_const(*document_), layer_id);
    if (!layer || !layer->IsLinework() || IsMaskPlane(layer_id)) {   // a edição de traços do Linework não se desfaz na sala
        replica_->TagUndoRef(client_ref, join_previous, {std::move(step_name), LayerOfPlane(layer_id)});
    }
    FlushStrokeBatch();   // TODOS os pontos saem antes do STROKE_END (o Host fecha o traco nele)
    stroke_end_times_[client_ref] = std::chrono::steady_clock::now();
    SendReliable(MsgType::StrokeEnd, Encode(StrokeEndMsg{client_ref}));
}

void CoopClient::RequestAddLayer(const std::string& name, int32_t above_layer_id, LayerType type) {
    if (SessionAlive()) {
        MarkAction();
        SendReliable(MsgType::LayerOpRequest,
                     Encode(LayerOpRequestMsg{++next_ref_, LayerOpKind::Add, name, above_layer_id, type}));
    }
}

bool CoopClient::HandleEditFrame(const Frame& frame) {
    if (stage_ != Stage::Ready || !replica_) {
        return false;
    }
    switch (frame.type) {
        case MsgType::RoomSettings: {
            const auto settings = DecodeRoomSettings(frame.payload);
            if (!settings) {
                return false;
            }
            replica_->SetMode(settings->mode);
            emit roomModeChanged(static_cast<int>(settings->mode));
            return true;
        }
        case MsgType::LayerOwners: {
            const auto table = DecodeLayerOwners(frame.payload);
            if (!table) {
                return false;
            }
            replica_->SetOwners(*table);
            emit ownersChanged();
            return true;
        }
        case MsgType::TileVersions: {
            const auto msg = DecodeTileVersions(frame.payload);
            if (!msg) {
                return false;
            }
            for (const TileVersionEntry& e : msg->entries) {
                replica_->SetTileVersion(e.layer_id, e.tx, e.ty, e.version);
            }
            return true;
        }
        case MsgType::LayerOwner: {
            const auto owner = DecodeLayerOwner(frame.payload);
            if (!owner) {
                return false;
            }
            replica_->SetOwner(*owner);
            emit ownersChanged();
            return true;
        }
        case MsgType::Commit:
            HandleCommit(frame);
            return true;
        case MsgType::CommitTile:
            HandleCommitTile(frame);
            return true;
        case MsgType::LayerOp:
            HandleLayerOp(frame);
            return true;
        case MsgType::Rejected:
            HandleRejected(frame);
            return true;
        case MsgType::LayerTree:
            HandleLayerTree(frame);
            return true;
        case MsgType::LineworkOp:
            HandleLineworkOp(frame);
            return true;
        case MsgType::CustomTipData:
            return true;
        case MsgType::StrokeBegin:
            HandleRemoteStrokeBegin(frame);
            return true;
        case MsgType::StrokePoints:
            HandleRemoteStrokePoints(frame);
            return true;
        case MsgType::StrokeEnd:
            HandleRemoteStrokeEnd(frame);
            return true;
        case MsgType::LayerChecksum:
            HandleLayerChecksum(frame);
            return true;
        default:
            return false;
    }
}

void CoopClient::RecordCommitLatency(const AppliedCommit& applied) {
    if (applied.header.author != my_id_) {
        return;
    }
    const auto it = stroke_end_times_.find(applied.header.client_ref);
    if (it == stroke_end_times_.end()) {
        return;
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - it->second);
    last_sync_ms_ = static_cast<int>(elapsed.count());
    stroke_end_times_.erase(it);
    emit networkLatencyUpdated(last_rtt_ms_, last_sync_ms_);
}

void CoopClient::OnCommitApplied(const AppliedCommit& applied) {
    RecordCommitLatency(applied);
    SendReadyHistoryRequests();
    if (applied.header.kind == CommitKind::Stroke) {
        emit remoteStrokeCommitted(applied.header.author, applied.header.client_ref);
    }
    emit tilesChanged(applied.header.layer_id, applied.tiles);
    if (applied.header.mask_state != MaskState::Unchanged) {
        emit layersChanged(-1);   // a máscara surgiu, saiu ou foi ligada: o painel e a tela inteira mudam
    }
    // Pedido efêmero, como o do checksum: sem conexão, a conferência periódica da camada repete.
    if (!applied.missing.empty() && conn_ && stage_ == Stage::Ready) {
        ++diff_resync_requests_;
        ResyncRequestMsg request{applied.header.layer_id, {}};
        if (applied.missing.size() <= kMaxDeltaTilesPerMsg) {
            request.tiles = applied.missing;
        }
        conn_->Send(MsgType::ResyncRequest, Encode(request));
    }
}

void CoopClient::HandleCommit(const Frame& frame) {
    const auto commit = DecodeCommit(frame.payload);
    std::optional<AppliedCommit> applied;
    if (!commit || !replica_->BeginCommit(*commit, applied)) {
        Fail(NetText::tr("A sala enviou uma edição inválida."));
        return;
    }
    if (applied) {
        OnCommitApplied(*applied);
    }
}

void CoopClient::HandleCommitTile(const Frame& frame) {
    const auto tile = DecodeCommitTile(frame.payload);
    std::optional<AppliedCommit> applied;
    if (!tile || !replica_->AddCommitTile(*tile, applied)) {
        Fail(NetText::tr("A sala enviou uma edição inválida."));
        return;
    }
    if (applied) {
        OnCommitApplied(*applied);
    }
}

void CoopClient::HandleLayerOp(const Frame& frame) {
    const auto op = DecodeLayerOp(frame.payload);
    if (!op || !replica_->ApplyLayerOp(*op)) {
        Fail(NetText::tr("A sala enviou uma edição inválida."));
        return;
    }
    emit layersChanged(op->author == my_id_ ? op->layer_id : -1);
    emit ownersChanged();
}

void CoopClient::HandleRejected(const Frame& frame) {
    const auto rejected = DecodeRejected(frame.payload);
    if (!rejected) {
        return;
    }
    stroke_end_times_.erase(rejected->client_ref);
    replica_->ForgetRequest(rejected->client_ref, rejected->reason);
    if (rejected->reason == RejectedReason::Invalid) {
        // O host tira pontas do cache (64, as mais antigas primeiro): o traço recusado pode ter
        // apontado para uma que ele já descartou. Esquecer o que foi enviado faz o próximo traço
        // reenviar ponta, quadros e textura.
        sent_tip_hashes_.clear();
    }
    const bool mask_changed = replica_->PendingChangesMask(rejected->client_ref);
    const TileList repaint = replica_->RollbackPending(rejected->client_ref);
    if (mask_changed) {
        emit layersChanged(-1);
    } else if (repaint.empty()) {
        // Recusado no BEGIN, antes de o traco terminar: desfaz no EndLocalStroke.
        rejected_refs_.insert(rejected->client_ref);
    } else {
        emit tilesChanged(-1, repaint);
    }
    emit editRejected(DescribeRejected(rejected->reason));
    SendReadyHistoryRequests();
}

void CoopClient::HandleRemoteStrokeBegin(const Frame& frame) {
    const auto msg = DecodeStrokeBegin(frame.payload);
    if (!msg || msg->author == 0 || msg->author == my_id_) {
        return;
    }
    const Color32 c = msg->color;
    const quint32 rgba = (static_cast<quint32>(c.r) << 24) | (static_cast<quint32>(c.g) << 16) |
                         (static_cast<quint32>(c.b) << 8) | static_cast<quint32>(c.a);
    const bool is_eraser = (StrokePaintMode(msg->params.mode, c) == BrushPaintMode::Eraser);
    emit remoteStrokeBegan(msg->author, msg->client_ref, msg->layer_id, msg->params.size, rgba,
                           is_eraser, msg->copies);
}

void CoopClient::HandleRemoteStrokePoints(const Frame& frame) {
    const auto msg = DecodeStrokePoints(frame.payload);
    if (!msg || msg->author == 0 || msg->author == my_id_ || msg->points.empty()) {
        return;
    }
    emit remoteStrokePoints(msg->author, msg->client_ref, msg->points);
}

void CoopClient::HandleRemoteStrokeEnd(const Frame& frame) {
    const auto msg = DecodeStrokeEnd(frame.payload);
    if (!msg || msg->author == 0 || msg->author == my_id_) {
        return;
    }
    emit remoteStrokeEnded(msg->author, msg->client_ref);
}

} // namespace Draw::Coop
