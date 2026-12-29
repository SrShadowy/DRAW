// CoopClient: retomar depois de queda de conexão (F35). Separado de coop_client.cpp (teto G5).
//
// O convidado guarda os quadros confiáveis que o Host ainda não confirmou (fila de reenvio) e conta
// os que recebeu. Quando a conexão cai sem a sala recusar, ele continua com o documento aberto,
// tenta de novo com espera crescente e volta com o token do Welcome. O Host responde de onde parou:
// cada lado reenvia só o que o outro não tem. Se o Host não tiver mais o que falta, manda o
// documento inteiro e a fila do convidado é reenviada por cima.

#include "coop_client.hpp"

#include "../io/draw_io.hpp"
#include "coop_room_transport.hpp"
#include "coop_tcp_transport.hpp"
#include "net_text.hpp"

#include <algorithm>

namespace Draw::Coop {

namespace {

// A espera dobra a cada tentativa; acima disto o deslocamento não cresce mais.
constexpr int kMaxBackoffDoublings = 8;

QString QueueNotice(size_t queued_actions) {
    if (queued_actions == 0) {
        return NetText::tr("Reconectando à sala...");
    }
    return NetText::tr("Reconectando à sala... %1 ação(ões) na fila").arg(queued_actions);
}

} // namespace

size_t CoopClient::QueuedActions() const noexcept {
    return action_marks_.size() + (replica_ ? replica_->WaitingRequests() : 0);
}

void CoopClient::DebugDropConnection() {
    if (conn_) {
        conn_->Abort();
    }
}

void CoopClient::OpenConnection() {
    stage_ = Stage::Connecting;
    awaiting_pong_ = false;
    CoopTransport* transport = nullptr;
    if (config_.room_id.isEmpty()) {
        transport = new TcpTransport(config_.host, config_.port);
    } else {
        transport = RoomTransport::ForGuest(config_.room_server, config_.room_id);
    }
    conn_ = std::make_unique<CoopConnection>(
        transport,
        [this](const Frame& frame) { OnFrame(frame); },
        [this]() {
            if (conn_->FailedToProve()) {
                Fail(NetText::tr("Este endereço não provou que conhece a senha da sala. Confira o endereço com quem criou a sala."));
                return;
            }
            const QString refusal = conn_->FailureReason();
            if (!refusal.isEmpty()) {
                OnLinkLost(refusal);
                return;
            }
            const bool had_session = (stage_ == Stage::Ready || resuming_);
            OnLinkLost(had_session ? NetText::tr("A conexão com a sala caiu.") : NetText::tr("Não foi possível conectar à sala."));
        });
    conn_->SetUrgentPolicy(&IsUrgentFromGuest);
    conn_->SetReadSlice(kReadSliceMs);
    connect(transport, &CoopTransport::Opened, this, &CoopClient::OnConnected);
    transport->Open();
}

void CoopClient::OnLinkLost(const QString& final_reason) {
    if (stage_ == Stage::Ended) {
        return;
    }
    const int window_ms = config_.timeouts.resume_window_ms;
    const bool can_resume = has_session_ && !intentional_leave_ && window_ms > 0;
    if (!can_resume) {
        Fail(final_reason);
        return;
    }
    if (!resuming_) {
        resuming_ = true;
        reconnect_attempt_ = 0;
        offline_since_.start();
    }
    // Aposenta: podemos estar dentro do laço de leitura desta conexão.
    RetireConnection(std::move(conn_), config_.timeouts.close_grace_ms);
    stage_ = Stage::Reconnecting;
    awaiting_pong_ = false;
    ack_timer_.stop();
    if (offline_since_.elapsed() >= window_ms) {
        Fail(final_reason);
        return;
    }
    const int doublings = std::min(reconnect_attempt_, kMaxBackoffDoublings);
    const int delay_ms = std::min(config_.timeouts.reconnect_max_ms,
                                  config_.timeouts.reconnect_base_ms << doublings);
    ++reconnect_attempt_;
    reconnect_timer_.start(delay_ms);
    emit networkNotice(NetworkNoticeKind::Reconnecting, QueueNotice(QueuedActions()), -1);
}

void CoopClient::TryReconnect() {
    if (stage_ != Stage::Reconnecting) {
        return;
    }
    OpenConnection();
}

void CoopClient::HandleResumed(const Frame& frame) {
    const auto resumed = DecodeResumed(frame.payload);
    // O Host diz quantos quadros meus já tem: abaixo do que ainda guardo não dá para completar;
    // acima do que enviei é mensagem inválida.
    if (stage_ == Stage::AwaitWelcome && resuming_ && resumed && resumed->document_replaced) {
        DropReplacedDocument();   // mudou de tamanho enquanto eu estava fora
        resuming_ = true;
    }
    if (stage_ != Stage::AwaitWelcome || !resuming_ || !resumed ||
        !outbox_.CanResendAfter(resumed->received) || !outbox_.Acknowledge(resumed->received)) {
        Fail(NetText::tr("Não foi possível retomar a sessão da sala."));
        return;
    }
    while (!action_marks_.empty() && action_marks_.front() <= resumed->received) {
        action_marks_.pop_front();
    }
    peers_ = resumed->peers;
    for (const PeerInfo& peer : peers_) {
        if (peer.peer_id == my_id_ && replica_) {
            replica_->SetSpectator(peer.role == PeerRole::Spectator);
        }
    }
    if (resumed->snapshot) {
        // O Host não tem mais o que perdi: vem o documento inteiro e o fluxo dele recomeça.
        ResetIncomingStream();
        stage_ = Stage::AwaitSnapshot;
        emit networkNotice(NetworkNoticeKind::Loading, NetText::tr("Aguardando documento da sala..."), -1);
        return;
    }
    stage_ = Stage::Ready;
    resuming_ = false;
    ResendPending();
    SendPingProbe();
    emit networkNotice(NetworkNoticeKind::Ok, NetText::tr("Reconectado à sala!"), -1);
    emit peersChanged();
    emit ownersChanged();
}

void CoopClient::HandleDocumentReset() {
    if (stage_ != Stage::Ready && stage_ != Stage::AwaitSnapshot && stage_ != Stage::Snapshot) {
        Fail(NetText::tr("A sala enviou uma mensagem inválida."));
        return;
    }
    DropReplacedDocument();
    if (stage_ == Stage::Ended) {
        return;
    }
    snapshot_.clear();
    stage_ = Stage::AwaitSnapshot;
    emit networkNotice(NetworkNoticeKind::Loading, NetText::tr("O anfitrião mudou o tamanho do canvas. Recebendo..."), -1);
}

void CoopClient::DropReplacedDocument() {
    if (document_) {
        emit documentAboutToReload();
        document_replaced_ = true;   // daqui até o documento novo chegar, nada de edição
    }
    dropped_actions_ += QueuedActions();
    DiscardStrokeBatch();
    open_stroke_ref_ = 0;
    outbox_.Reset();
    action_marks_.clear();
    if (replica_) {
        replica_->DropWaitingRequests();
    }
    sent_tip_hashes_.clear();   // uma ponta a caminho foi ignorada pelo anfitrião: vai de novo
    ack_timer_.stop();
    ResetIncomingStream();
    awaiting_pong_ = false;
    resuming_ = false;
}

void CoopClient::HandleAck(const Frame& frame) {
    const auto ack = DecodeAck(frame.payload);
    if (stage_ != Stage::Ready || !ack || !outbox_.Acknowledge(ack->received)) {
        Fail(NetText::tr("A sala enviou uma mensagem inválida."));
        return;
    }
    while (!action_marks_.empty() && action_marks_.front() <= ack->received) {
        action_marks_.pop_front();
    }
}

void CoopClient::HandlePeerLink(const Frame& frame) {
    const auto link = DecodePeerLink(frame.payload);
    if (!link || link->peer_id == my_id_) {
        return;
    }
    emit remotePeerLink(link->peer_id, link->online);
}

void CoopClient::SendReliable(MsgType type, const Bytes& payload) {
    SharedFrame frame = std::make_shared<const Bytes>(EncodeFrame(type, payload));
    const bool online = (conn_ != nullptr && stage_ == Stage::Ready);
    if (!outbox_.Push(frame) && !online) {
        // Sem conexão e sem onde guardar: as ações não teriam como chegar ao Host em ordem.
        Fail(NetText::tr("Muitas ações acumuladas sem conexão: a sessão da sala foi encerrada."));
        return;
    }
    if (online) {
        conn_->SendFrame(frame);
    }
}

void CoopClient::MarkAction() {
    action_marks_.push_back(outbox_.SentCount() + 1);
}

void CoopClient::ResendPending() {
    if (!conn_) {
        return;
    }
    outbox_.ForEachAfter(outbox_.AckedCount(), [this](const SharedFrame& frame) {
        conn_->SendFrame(frame);
    });
}

void CoopClient::ScheduleAck() {
    if (!ack_timer_.isActive()) {
        ack_timer_.start(config_.timeouts.ack_delay_ms);
    }
}

void CoopClient::SendAck() {
    if (!conn_ || stage_ != Stage::Ready || rx_count_ == rx_acked_) {
        return;
    }
    rx_acked_ = rx_count_;
    conn_->Send(MsgType::Ack, Encode(AckMsg{rx_count_}));
}

void CoopClient::ResetIncomingStream() noexcept {
    rx_count_ = 0;
    rx_acked_ = 0;
}

void CoopClient::CloseOpenStroke() {
    if (open_stroke_ref_ == 0) {
        return;
    }
    const uint32_t ref = open_stroke_ref_;
    FlushStrokeBatch();
    open_stroke_ref_ = 0;
    SendReliable(MsgType::StrokeEnd, Encode(StrokeEndMsg{ref}));
}

bool CoopClient::LoadSnapshotIntoSession() {
    // Carrega num Canvas à parte: se falhar, o documento que o usuário vê fica intacto.
    auto loaded = std::make_shared<Canvas>(1, 1);
    DrawLoadReport report;
    const Status status = DrawIO::LoadFromBuffer(snapshot_.data(), snapshot_.size(), *loaded, &report);
    if (!IsOk(status) || report.dropped_tiles > 0) {
        return false;
    }
    // O modo da sala e os donos das camadas chegam logo depois do documento. Até lá valem os que eu já
    // sabia: sem isto, pintar nesse instante era recusado na minha própria camada.
    const RoomMode mode = Mode();
    const LayerOwnersMsg owners = replica_ ? replica_->Owners() : LayerOwnersMsg{};
    if (document_) {
        // Retomada com o documento inteiro: troca o conteúdo do MESMO Canvas (a UI já o mostra).
        emit documentAboutToReload();   // a UI encerra o traço em andamento pelo caminho normal
        CloseOpenStroke();
        replica_.reset();   // aponta para o conteúdo antigo
        const Layer* active = document_->ActiveLayer();
        const int active_id = active ? active->Id() : -1;
        *document_ = std::move(*loaded);
        // O arquivo traz a camada ativa do anfitrião; cada um continua na sua.
        if (const int index = document_->FindLayerIndexById(active_id); index >= 0) {
            document_->SetActiveLayerIndex(static_cast<size_t>(index));
        }
    } else {
        document_ = std::move(loaded);
    }
    // O documento e a réplica existem ANTES de processar a próxima mensagem: commits que o Host
    // gerou depois do snapshot chegam em seguida, na mesma fila TCP.
    replica_ = std::make_unique<CoopReplica>(*document_, my_id_, snapshot_base_seq_);
    replica_->SetMode(mode);
    replica_->SetOwners(owners);
    for (const PeerInfo& peer : peers_) {
        if (peer.peer_id == my_id_) {
            replica_->SetSpectator(peer.role == PeerRole::Spectator);
        }
    }
    document_replaced_ = false;
    expected_tree_ = CaptureTree(*document_);
    rejected_refs_.clear();
    stroke_end_times_.clear();
    return true;
}

} // namespace Draw::Coop
