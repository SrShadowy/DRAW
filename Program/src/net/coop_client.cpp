#include "coop_client.hpp"
#include "coop_auth.hpp"
#include "net_text.hpp"
#include "../io/draw_io.hpp"

#include <QTcpSocket>
#include <algorithm>
#include <utility>
#include <zlib.h>

namespace Draw::Coop {

CoopClient::CoopClient(QObject* parent) : CoopSession(parent) {
    connect(&heartbeat_, &QTimer::timeout, this, &CoopClient::OnHeartbeat);
    heartbeat_.setInterval(kPingIntervalMs);
    stroke_batch_timer_.setSingleShot(true);
    connect(&stroke_batch_timer_, &QTimer::timeout, this, &CoopClient::FlushStrokeBatch);
    ack_timer_.setSingleShot(true);
    connect(&ack_timer_, &QTimer::timeout, this, &CoopClient::SendAck);
    reconnect_timer_.setSingleShot(true);
    connect(&reconnect_timer_, &QTimer::timeout, this, &CoopClient::TryReconnect);
}

CoopClient::~CoopClient() {
    stroke_batch_timer_.stop();
    // Destruir a sessão é sair da sala: sem o Bye o Host guardaria a vaga à espera de uma volta.
    if (conn_ && stage_ != Stage::Ended && stage_ != Stage::Idle) {
        conn_->Send(MsgType::Bye);
    }
    // Aposenta em vez de abortar: um BYE ainda na fila precisa sair (Leave + deleteLater).
    RetireConnection(std::move(conn_), config_.timeouts.close_grace_ms);
}

void CoopClient::Connect(const ClientConfig& config) {
    if (stage_ != Stage::Idle) {
        return;
    }
    if (!IsValidNick(config.nick)) {
        Fail(NetText::tr("Apelido inválido (1 a 32 caracteres, sem quebras de linha)."));
        return;
    }
    config_ = config;
    stage_ = Stage::Connecting;
    awaiting_pong_ = false;
    net_degraded_ = false;
    intentional_leave_ = false;
    last_snapshot_percent_ = -1;
    last_rtt_ms_ = -1;
    last_sync_ms_ = -1;
    stroke_end_times_.clear();
    DiscardStrokeBatch();
    stroke_batch_timer_.setInterval(config_.timeouts.stroke_batch_ms);
    outbox_ = ReliableOutbox(config_.resend);
    action_marks_.clear();
    ResetIncomingStream();
    has_session_ = false;
    resuming_ = false;
    open_stroke_ref_ = 0;
    OpenConnection();
    heartbeat_.setInterval(config_.timeouts.ping_interval_ms);
    heartbeat_.start();
    emit networkNotice(NetworkNoticeKind::Loading, NetText::tr("Conectando à sala..."), -1);
}

void CoopClient::SendLocalCursor(const CursorMsg& cursor) {
    if (stage_ != Stage::Ready || !conn_) {
        return;
    }
    CursorMsg out = cursor;
    out.peer_id = my_id_;
    conn_->Send(MsgType::Cursor, Encode(out));
}

void CoopClient::Leave() {
    if (stage_ == Stage::Ended || stage_ == Stage::Idle) {
        return;
    }
    intentional_leave_ = true;
    if (conn_) {
        conn_->Send(MsgType::Bye);
    }
    Fail(NetText::tr("Você saiu da sala."));
}

void CoopClient::OnConnected() {
    stage_ = Stage::AwaitChallenge;
    client_nonce_ = RandomNonce();
    if (resuming_) {
        // Volta com o token do Welcome e o ponto em que o fluxo do Host parou para mim.
        conn_->Send(MsgType::Resume, Encode(ResumeMsg{config_.app_version, config_.nick, client_nonce_,
                                                      session_token_, rx_count_}));
        return;
    }
    conn_->Send(MsgType::Hello, Encode(HelloMsg{config_.app_version, config_.nick, client_nonce_}));
}

void CoopClient::OnFrame(const Frame& frame) {
    if (stage_ == Stage::Ready && IsReliableFromHost(frame.type)) {
        ++rx_count_;
        ScheduleAck();
    }
    switch (frame.type) {
        case MsgType::Challenge:
            HandleChallenge(frame);
            return;
        case MsgType::Welcome:
            HandleWelcome(frame);
            return;
        case MsgType::SnapshotBegin:
            HandleSnapshotBegin(frame);
            return;
        case MsgType::SnapshotChunk:
            HandleSnapshotChunk(frame);
            return;
        case MsgType::SnapshotEnd:
            HandleSnapshotEnd();
            return;
        case MsgType::PeerJoined:
            HandlePeerJoined(frame);
            return;
        case MsgType::PeerLeft:
            HandlePeerLeft(frame);
            return;
        case MsgType::Cursor: {
            const auto cursor = DecodeCursor(frame.payload);
            if (stage_ == Stage::Ready && cursor && cursor->peer_id != my_id_) {
                emit remoteCursor(*cursor);
            }
            return;
        }
        case MsgType::Reject:
            HandleReject(frame);
            return;
        case MsgType::Ping: {
            // Simetria com o Host: antes do handshake um Ping e descartado, nunca ecoado.
            // Nunca ecoar o payload cru: um peer pode mandar ate 1 MiB por ping. Valida o token
            // (exatamente 8 bytes) e responde com o Pong canonico; invalido = ignorado.
            if (stage_ != Stage::Ready) {
                return;
            }
            const auto ping = DecodePing(frame.payload);
            if (ping) {
                conn_->Send(MsgType::Pong, Encode(*ping));
            }
            return;
        }
        case MsgType::Pong:
            HandlePong(frame);
            return;
        case MsgType::Ack:
            HandleAck(frame);
            return;
        case MsgType::DocumentReset:
            HandleDocumentReset();
            return;
        case MsgType::Resumed:
            HandleResumed(frame);
            return;
        case MsgType::PeerLink:
            HandlePeerLink(frame);
            return;
        default:
            if (!HandleEditFrame(frame)) {
                Fail(NetText::tr("A sala enviou uma mensagem inválida."));
            }
            return;
    }
}

void CoopClient::HandleChallenge(const Frame& frame) {
    const auto challenge = DecodeChallenge(frame.payload);
    if (stage_ != Stage::AwaitChallenge || !challenge) {
        Fail(NetText::tr("A sala enviou uma mensagem inválida."));
        return;
    }
    room_name_ = challenge->room_name;
    stage_ = Stage::AwaitWelcome;
    AuthMsg auth;
    auth.proof = ComputeAuthProof(config_.password, challenge->host_nonce, client_nonce_);
    conn_->Send(MsgType::Auth, Encode(auth));
}

void CoopClient::HandleWelcome(const Frame& frame) {
    const auto welcome = DecodeWelcome(frame.payload);
    if (stage_ != Stage::AwaitWelcome || !welcome) {
        Fail(NetText::tr("A sala enviou uma mensagem inválida."));
        return;
    }
    // Welcome numa volta = o Host não me reconheceu (prazo vencido): sou um participante novo. O
    // que estava na fila era do participante antigo e não tem mais para onde ir.
    if (resuming_) {
        outbox_.Reset();
        action_marks_.clear();
        DiscardStrokeBatch();
        open_stroke_ref_ = 0;
    }
    ResetIncomingStream();
    my_id_ = welcome->peer_id;
    peers_ = welcome->peers;
    session_token_ = welcome->session_token;
    has_session_ = true;
    stage_ = Stage::AwaitSnapshot;
    emit networkNotice(NetworkNoticeKind::Loading, NetText::tr("Aguardando documento da sala..."), -1);
}

void CoopClient::HandleSnapshotBegin(const Frame& frame) {
    const auto begin = DecodeSnapshotBegin(frame.payload);
    if (stage_ != Stage::AwaitSnapshot || !begin) {
        Fail(NetText::tr("A sala enviou um documento inválido."));
        return;
    }
    snapshot_expected_ = begin->total_bytes;
    snapshot_crc_ = begin->crc32;
    snapshot_base_seq_ = begin->base_seq;
    snapshot_.clear();   // sem reserve(): o tamanho declarado nao e confiavel ate chegar
    stage_ = Stage::Snapshot;
    last_snapshot_percent_ = 0;
    emit networkNotice(NetworkNoticeKind::Progress,
                       FormatSnapshotProgress(NetText::tr("Carregando sala"), 0, snapshot_expected_), 0);
}

void CoopClient::HandleSnapshotChunk(const Frame& frame) {
    if (stage_ != Stage::Snapshot || snapshot_.size() + frame.payload.size() > snapshot_expected_) {
        Fail(NetText::tr("A sala enviou um documento inválido."));
        return;
    }
    snapshot_.insert(snapshot_.end(), frame.payload.begin(), frame.payload.end());
    int percent = 0;
    const QString text = FormatSnapshotProgress(NetText::tr("Carregando sala"), snapshot_.size(),
                                                snapshot_expected_, &percent);
    if (percent != last_snapshot_percent_ || snapshot_.size() == snapshot_expected_) {
        last_snapshot_percent_ = percent;
        emit networkNotice(NetworkNoticeKind::Progress, text, percent);
    }
}

void CoopClient::HandleSnapshotEnd() {
    const uint32_t crc = static_cast<uint32_t>(
        crc32(0L, snapshot_.data(), static_cast<uInt>(snapshot_.size())));
    if (stage_ != Stage::Snapshot || snapshot_.size() != snapshot_expected_ || crc != snapshot_crc_) {
        Fail(NetText::tr("O documento da sala chegou corrompido."));
        return;
    }
    emit networkNotice(NetworkNoticeKind::Progress, NetText::tr("Abrindo documento... 100%"), 100);
    const bool reloading = (document_ != nullptr);
    const bool resized = document_replaced_;
    if (!LoadSnapshotIntoSession()) {
        Fail(NetText::tr("O documento da sala não pôde ser aberto (versões diferentes do DRAW?)."));
        return;
    }
    stage_ = Stage::Ready;
    resuming_ = false;
    if (reloading) {
        emit documentReloaded();
    } else {
        emit snapshotReceived(snapshot_);
    }
    Bytes().swap(snapshot_);
    if (stage_ != Stage::Ready) {
        return;   // a UI pode ter saido da sala ao tratar o snapshot
    }
    conn_->Send(MsgType::Ready);
    ResendPending();   // o que ficou na fila enquanto eu estava fora vai por cima do documento novo
    SendPingProbe();   // mede o RTT inicial logo ao entrar em vez de esperar 5 s
    const QString done = resized     ? NetText::tr("O anfitrião mudou o canvas para %1 × %2 px.")
                                           .arg(document_->Width()).arg(document_->Height())
                         : reloading ? NetText::tr("Reconectado à sala!")
                                     : NetText::tr("Conectado à sala!");
    emit networkNotice(NetworkNoticeKind::Ok, done, -1);
    emit peersChanged();
    if (reloading) {
        emit layersChanged(-1);
        emit ownersChanged();
        if (const size_t dropped = std::exchange(dropped_actions_, 0); dropped > 0) {
            emit editRejected(done + NetText::tr(" %1 ação(ões) sua(s) não chegaram a tempo e podem ter se perdido.")
                                         .arg(dropped));
        }
        return;
    }
    emit joined();
}

void CoopClient::HandlePeerJoined(const Frame& frame) {
    const auto peer = DecodePeerInfo(frame.payload);
    if (!peer) {
        return;
    }
    peers_.erase(std::remove_if(peers_.begin(), peers_.end(),
                                [&peer](const PeerInfo& p) { return p.peer_id == peer->peer_id; }),
                 peers_.end());
    peers_.push_back(*peer);
    if (replica_ && peer->peer_id == my_id_) {
        replica_->SetSpectator(peer->role == PeerRole::Spectator);
        emit ownersChanged();
    }
    emit peersChanged();
}

void CoopClient::HandlePeerLeft(const Frame& frame) {
    const auto left = DecodePeerLeft(frame.payload);
    if (!left) {
        return;
    }
    peers_.erase(std::remove_if(peers_.begin(), peers_.end(),
                                [&left](const PeerInfo& p) { return p.peer_id == left->peer_id; }),
                 peers_.end());
    emit remotePeerLeft(left->peer_id);
    emit peersChanged();
}

void CoopClient::HandleReject(const Frame& frame) {
    const auto reject = DecodeReject(frame.payload);
    Fail(reject ? DescribeReject(reject->reason) : NetText::tr("A sala recusou a conexão."));
}

void CoopClient::HandlePong(const Frame& frame) {
    const auto pong = DecodePing(frame.payload);
    if (stage_ != Stage::Ready || !pong || !awaiting_pong_ || pong->token != pending_ping_token_) {
        return;
    }
    awaiting_pong_ = false;
    const qint64 rtt = ping_rtt_timer_.elapsed();
    last_rtt_ms_ = static_cast<int>(rtt);
    emit networkLatencyUpdated(last_rtt_ms_, last_sync_ms_);
    if (rtt >= config_.timeouts.slow_rtt_ms) {
        net_degraded_ = true;
        emit networkNotice(NetworkNoticeKind::Slow,
                           NetText::tr("Conexão lenta (ping %1 ms)").arg(rtt), -1);
    } else if (net_degraded_) {
        net_degraded_ = false;
        emit networkNotice(NetworkNoticeKind::Ok,
                           NetText::tr("Conexão normalizada (%1 ms)").arg(rtt), -1);
    }
}

void CoopClient::SendPingProbe() {
    if (!conn_ || stage_ != Stage::Ready || awaiting_pong_) {
        return;   // ja ha uma medicao em voo: nao reinicia o relogio nem empilha outro ping
    }
    pending_ping_token_ = ++ping_token_;
    ping_rtt_timer_.restart();
    awaiting_pong_ = true;
    conn_->Send(MsgType::Ping, Encode(PingMsg{pending_ping_token_}));
}

void CoopClient::OnHeartbeat() {
    if (!conn_ || conn_->IsClosing()) {
        return;
    }
    // Handshake: desde a conexao. Entrando: prazo de snapshot (o Host pode estar serializando um
    // documento grande sem mandar nada). Pronto: idle. Os dois ultimos sobre ATIVIDADE.
    const bool handshaking = (stage_ == Stage::Connecting || stage_ == Stage::AwaitChallenge ||
                              stage_ == Stage::AwaitWelcome);
    const bool joining = (stage_ == Stage::AwaitSnapshot || stage_ == Stage::Snapshot);
    const bool expired = handshaking
        ? conn_->MsSinceConnect() > config_.timeouts.handshake_ms
        : conn_->MsSinceLastActivity() >
              (joining ? config_.timeouts.snapshot_ms : config_.timeouts.idle_ms);
    if (expired) {
        OnLinkLost(handshaking ? NetText::tr("A sala não respondeu.") : NetText::tr("A sala parou de responder."));
        return;
    }
    if (stage_ == Stage::Ready) {
        const qint64 idle_ms = conn_->MsSinceLastActivity();
        if (config_.timeouts.idle_ms > config_.timeouts.stall_warning_ms &&
            idle_ms >= config_.timeouts.stall_warning_ms) {
            net_degraded_ = true;
            constexpr int kMsPerSec = 1000;
            const int secs = static_cast<int>(idle_ms / kMsPerSec);
            emit networkNotice(NetworkNoticeKind::Unstable,
                               NetText::tr("Conexão instável (sem resposta há %1s)...").arg(secs), -1);
        } else if (conn_->BytesToWrite() >= static_cast<qint64>(kBackpressureWarningBytes)) {
            net_degraded_ = true;
            emit networkNotice(NetworkNoticeKind::Slow, NetText::tr("Rede lenta — sincronizando traços..."), -1);
        }
        SendPingProbe();
    }
}

void CoopClient::Fail(const QString& reason) {
    if (stage_ == Stage::Ended) {
        return;
    }
    stage_ = Stage::Ended;
    resuming_ = false;
    heartbeat_.stop();
    ack_timer_.stop();
    reconnect_timer_.stop();
    DiscardStrokeBatch();
    peers_.clear();
    if (!intentional_leave_) {
        emit networkNotice(NetworkNoticeKind::Disconnected, reason, -1);
    }
    // Aposenta: o que estiver na fila (BYE do Leave) sai antes de fechar; a destruicao e adiada
    // (podemos estar dentro do laco de leitura desta conexao) e tem prazo se a sala parou de ler.
    RetireConnection(std::move(conn_), config_.timeouts.close_grace_ms);
    emit ended(reason);
}

} // namespace Draw::Coop
