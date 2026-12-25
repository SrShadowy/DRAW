#include "coop_host.hpp"
#include "coop_auth.hpp"

#include "../io/draw_io.hpp"
#include "net_text.hpp"

#include <QTcpSocket>
#include <algorithm>

namespace Draw::Coop {


CoopHost::CoopHost(QObject* parent) : CoopSession(parent) {
    connect(&server_, &QTcpServer::newConnection, this, &CoopHost::OnNewConnection);
    connect(&heartbeat_, &QTimer::timeout, this, &CoopHost::OnHeartbeat);
    heartbeat_.setInterval(kPingIntervalMs);
    ack_timer_.setSingleShot(true);
    connect(&ack_timer_, &QTimer::timeout, this, &CoopHost::SendPendingAcks);
}

CoopHost::~CoopHost() {
    server_.close();
    // Aposenta em vez de abortar: REJECT(HostClosed) ainda na fila precisa chegar aos convidados
    // mesmo que a sala seja destruida logo apos Leave() (o controlador usa deleteLater).
    for (auto& [key, peer] : peers_) {
        RetireConnection(std::move(peer.conn), config_.timeouts.close_grace_ms);
    }
    peers_.clear();
}

size_t CoopHost::PeerEncodeCount() const noexcept {
    size_t total = 0;
    for (const auto& [key, peer] : peers_) {
        if (peer.conn) {
            total += peer.conn->FramesEncoded();
        }
    }
    return total;
}

bool CoopHost::Start(const HostConfig& config, QString& error) {
    if (!IsValidNick(config.nick)) {
        error = NetText::tr("Apelido inválido (1 a 32 caracteres, sem quebras de linha).");
        return false;
    }
    const bool loopback_only = config.bind_address.isLoopback();
    if (!loopback_only && config.password.empty()) {
        error = NetText::tr("Defina uma senha: a sala ficará visível na rede.");
        return false;
    }
    if (!config.snapshot_provider && !config.document) {
        error = NetText::tr("Nenhum documento para compartilhar.");
        return false;
    }
    config_ = config;
    if (config_.document) {
        authority_ = std::make_unique<CoopAuthority>(*config_.document, config_.mode);
        last_tree_ = CaptureTree(*config_.document);
        if (!config_.snapshot_provider) {
            std::shared_ptr<Canvas> doc = config_.document;
            config_.snapshot_provider = [doc]() {
                Bytes bytes;
                if (!IsOk(DrawIO::SaveToBuffer(*doc, bytes))) {
                    bytes.clear();
                }
                return bytes;
            };
        }
    }
    config_.max_peers = std::clamp<size_t>(config.max_peers, 1, kMaxPeers);
    if (!server_.listen(config_.bind_address, config_.port)) {
        error = NetText::tr("Não foi possível abrir a porta ") + QString::number(config_.port) + ": " +
                server_.errorString();
        return false;
    }
    heartbeat_.setInterval(config_.timeouts.ping_interval_ms);
    heartbeat_.start();
    uptime_.start();
    auth_failures_.clear();
    auth_bans_.clear();
    StartChecksumTimer();
    emit peersChanged();
    return true;
}

uint16_t CoopHost::ServerPort() const {
    return server_.serverPort();
}

std::vector<PeerInfo> CoopHost::Peers() const {
    std::vector<PeerInfo> list;
    PeerInfo self;
    self.peer_id = kHostPeerId;
    self.nick = config_.nick;
    self.color_rgba = PeerColorFor(kHostPeerId);
    list.push_back(self);
    for (const auto& [key, peer] : peers_) {
        if (InRoom(peer) && !peer.conn->IsClosing()) {
            list.push_back(peer.info);
        }
    }
    // Quem caiu e ainda pode voltar continua na sala (F35).
    for (const auto& [peer_id, suspended] : suspended_) {
        if (suspended.was_ready) {
            list.push_back(suspended.info);
        }
    }
    return list;
}

void CoopHost::SendLocalCursor(const CursorMsg& cursor) {
    CursorMsg out = cursor;
    out.peer_id = kHostPeerId;
    Broadcast(MsgType::Cursor, Encode(out), kHostPeerId);
}

void CoopHost::Leave() {
    if (!server_.isListening()) {
        return;
    }
    heartbeat_.stop();
    ack_timer_.stop();
    server_.close();
    suspended_.clear();
    const SharedFrame closing_frame = std::make_shared<const Bytes>(
        EncodeFrame(MsgType::Reject, Encode(RejectMsg{RejectReason::HostClosed, {}})));
    for (auto& [key, peer] : peers_) {
        peer.conn->SendFrame(closing_frame);
        peer.conn->Close(config_.timeouts.close_grace_ms);
    }
    emit ended(NetText::tr("A sala foi encerrada."));
}

void CoopHost::OnNewConnection() {
    while (QTcpSocket* socket = server_.nextPendingConnection()) {
        // O QTcpServer e PAI dos sockets aceitos e os apagaria junto com ele — inclusive os
        // aposentados, ainda enviando o REJECT(HostClosed). A conexao passa a ser a unica dona.
        socket->setParent(nullptr);
        bool ok_v4 = false;
        const quint32 v4 = socket->peerAddress().toIPv4Address(&ok_v4);
        const QString ip = ok_v4 ? QHostAddress(v4).toString() : socket->peerAddress().toString();
        const auto ban_it = auth_bans_.find(ip);
        if (ban_it != auth_bans_.end()) {
            if (uptime_.elapsed() < ban_it->second) {
                socket->abort();
                socket->deleteLater();
                continue;
            }
            auth_bans_.erase(ban_it);
        }
        int unauth_from_ip = 0;
        for (const auto& [k, p] : peers_) {
            if (p.peer_ip == ip && (p.stage == Stage::AwaitHello || p.stage == Stage::AwaitAuth) &&
                p.conn && !p.conn->IsClosing()) {
                ++unauth_from_ip;
            }
        }
        if (unauth_from_ip >= kMaxUnauthPerIp) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        const uint64_t key = next_key_++;
        Peer peer;
        peer.peer_ip = ip;
        peer.conn = std::make_unique<CoopConnection>(
            socket,
            [this, key](const Frame& frame) { OnFrame(key, frame); },
            [this, key]() { Drop(key); });
        peer.conn->SetUrgentPolicy(&IsUrgentFromHost);
        peer.conn->SetReadSlice(kHostReadSliceMs);
        auto [it, inserted] = peers_.emplace(key, std::move(peer));
        // A contagem ja inclui este recem-chegado.
        if (ReadyOrJoiningCount() > config_.max_peers) {
            Reject(it->second, RejectReason::RoomFull);
        }
    }
}

void CoopHost::OnFrame(uint64_t key, const Frame& frame) {
    auto it = peers_.find(key);
    if (it == peers_.end() || it->second.conn->IsClosing()) {
        return;
    }
    Peer& peer = it->second;
    if (CutIfBacklogged(peer)) {
        return;   // pede sem ler as respostas
    }
    if (peer.stage == Stage::Ready && IsReliableFromGuest(frame.type)) {
        NoteReliableFrame(peer);
    }
    switch (frame.type) {
        case MsgType::Hello:
            HandleHello(peer, frame);
            return;
        case MsgType::Resume:
            HandleResume(peer, frame);
            return;
        case MsgType::Ack:
            HandleAck(peer, frame);
            return;
        case MsgType::Auth:
            HandleAuth(key, peer, frame);
            return;
        case MsgType::Ready:
            HandleReady(peer);
            return;
        case MsgType::Cursor:
            HandleCursor(peer, frame);
            return;
        case MsgType::Ping: {
            if (peer.stage != Stage::AwaitReady && peer.stage != Stage::Ready) {
                Reject(peer, RejectReason::ProtocolError, "ping antes de autenticar");
                return;
            }
            // Payload de Ping e entrada nao confiavel: valida (8 bytes) e devolve o Pong canonico.
            const auto ping = DecodePing(frame.payload);
            if (ping) {
                peer.conn->Send(MsgType::Pong, Encode(*ping));
            }
            return;
        }
        case MsgType::Pong:
            if (peer.stage != Stage::AwaitReady && peer.stage != Stage::Ready) {
                Reject(peer, RejectReason::ProtocolError, "pong antes de autenticar");
                return;
            }
            HandlePong(peer, frame);
            return;
        case MsgType::Bye:
            peer.sent_bye = true;
            peer.conn->Close(config_.timeouts.close_grace_ms);   // Drop vem pelo fechamento
            return;
        default:
            if (!HandleEditFrame(peer, frame)) {
                Reject(peer, RejectReason::ProtocolError, "mensagem inesperada");
            }
            return;
    }
}

void CoopHost::HandleHello(Peer& peer, const Frame& frame) {
    const auto hello = DecodeHello(frame.payload);
    if (peer.stage != Stage::AwaitHello || !hello) {
        Reject(peer, RejectReason::ProtocolError);
        return;
    }
    if (hello->app_version != config_.app_version) {
        Reject(peer, RejectReason::VersionMismatch);
        return;
    }
    if (NickInUse(hello->nick)) {
        Reject(peer, RejectReason::BadNickname, "apelido em uso");
        return;
    }
    // Quem caiu e ainda pode voltar ocupa a vaga dele.
    if (ParticipantCount() >= config_.max_peers) {
        Reject(peer, RejectReason::RoomFull);
        return;
    }
    peer.info.nick = hello->nick;
    peer.client_nonce = hello->client_nonce;
    peer.host_nonce = RandomNonce();
    peer.stage = Stage::AwaitAuth;
    peer.conn->Send(MsgType::Challenge, Encode(ChallengeMsg{peer.host_nonce, config_.room_name}));
}

void CoopHost::HandleAuth(uint64_t key, Peer& peer, const Frame& frame) {
    const auto auth = DecodeAuth(frame.payload);
    if (peer.stage != Stage::AwaitAuth || !auth) {
        Reject(peer, RejectReason::ProtocolError);
        return;
    }
    const AuthProof expected = ComputeAuthProof(config_.password, peer.host_nonce, peer.client_nonce);
    if (!ProofEquals(expected, auth->proof)) {
        const int fails = ++auth_failures_[peer.peer_ip];
        if (fails >= kMaxAuthFailuresPerIp) {
            auth_bans_[peer.peer_ip] = uptime_.elapsed() + kAuthBanDurationMs;
            auth_failures_.erase(peer.peer_ip);
        }
        Reject(peer, RejectReason::WrongPassword);
        return;
    }
    auth_failures_.erase(peer.peer_ip);
    if (peer.resume_peer_id != 0) {
        if (ResumeSession(key, peer)) {
            return;
        }
        // A sessão venceu entre o Resume e a prova: entra como participante novo.
        peer.resume_peer_id = 0;
        if (NickInUse(peer.info.nick, &peer) || ParticipantCount() >= config_.max_peers) {
            Reject(peer, NickInUse(peer.info.nick, &peer) ? RejectReason::BadNickname
                                                           : RejectReason::RoomFull);
            return;
        }
    }
    peer.info.peer_id = next_peer_id_++;
    peer.info.color_rgba = PeerColorFor(peer.info.peer_id);
    peer.info.role = PeerRole::Painter;
    peer.stage = Stage::AwaitReady;

    WelcomeMsg welcome;
    welcome.peer_id = peer.info.peer_id;
    welcome.peers = Peers();
    welcome.peers.push_back(peer.info);
    peer.link = LinkState{};
    peer.link.outbox = ReliableOutbox(config_.resend);
    peer.link.session_token = RandomNonce();
    welcome.session_token = peer.link.session_token;
    peer.conn->Send(MsgType::Welcome, Encode(welcome));
    StartSnapshot(key, peer);
}

void CoopHost::HandleReady(Peer& peer) {
    if (peer.stage != Stage::AwaitReady) {
        Reject(peer, RejectReason::ProtocolError);
        return;
    }
    if (peer.stale_readies > 0) {
        --peer.stale_readies;   // era do documento de antes do redimensionamento (F44d)
        return;
    }
    peer.stage = Stage::Ready;
    peer.reloading = false;
    peer.link.document_replaced = false;
    Broadcast(MsgType::PeerJoined, Encode(peer.info), peer.info.peer_id, /*include_joining=*/true);
    if (peer.resumed) {
        // Voltou pelo caminho do documento inteiro: para os outros ele nunca saiu, só reconectou.
        peer.resumed = false;
        Broadcast(MsgType::PeerLink, Encode(PeerLinkMsg{peer.info.peer_id, true}), peer.info.peer_id,
                  /*include_joining=*/true);
        emit networkNotice(NetworkNoticeKind::Ok,
                           NetText::tr("%1 reconectou.").arg(QString::fromStdString(peer.info.nick)), -1);
        emit remotePeerLink(peer.info.peer_id, true);
    }
    SendOfflinePeersTo(peer);
    SendPingProbe(peer);
    emit peersChanged();
}

void CoopHost::HandleCursor(Peer& peer, const Frame& frame) {
    const auto cursor = DecodeCursor(frame.payload);
    if (peer.stage != Stage::Ready || !cursor) {
        return;   // cursor e efemero: descartar e mais seguro que derrubar por isso
    }
    const bool hiding = peer.last_cursor_visible && !cursor->visible;
    if (peer.has_cursor_frame && !hiding && peer.cursor_rate_timer.elapsed() < kMinCursorRelayMs) {
        return;
    }
    peer.has_cursor_frame = true;
    peer.last_cursor_visible = cursor->visible;
    peer.cursor_rate_timer.restart();
    CursorMsg relayed = *cursor;
    relayed.peer_id = peer.info.peer_id;   // nunca confiar no id declarado pelo cliente
    Broadcast(MsgType::Cursor, Encode(relayed), peer.info.peer_id);
    emit remoteCursor(relayed);
}

void CoopHost::Reject(Peer& peer, RejectReason reason, const std::string& detail) {
    peer.final_close = true;   // recusado: não fica à espera de volta
    peer.conn->Send(MsgType::Reject, Encode(RejectMsg{reason, detail}));
    // Com prazo: o REJECT sai antes de fechar; se o par parou de ler, abort() no fim do prazo.
    // O peer e removido quando a conexao fechar (Drop pelo handler de fechamento).
    peer.conn->Close(config_.timeouts.close_grace_ms);
}

void CoopHost::Broadcast(MsgType type, const Bytes& payload, uint16_t except_peer_id,
                         bool include_joining) {
    // Codifica UMA vez. Antes cada Send() refazia EncodeFrame (alocacao + copia do payload),
    // multiplicando o trabalho pelo numero de peers (medido ~8x com kMaxPeers).
    BroadcastFrame(std::make_shared<const Bytes>(EncodeFrame(type, payload)), except_peer_id, include_joining);
}

void CoopHost::BroadcastFrame(const SharedFrame& frame, uint16_t except_peer_id,
                              bool include_joining) {
    for (auto& [key, peer] : peers_) {
        const bool target = peer.stage == Stage::Ready ||
                            (include_joining && peer.stage == Stage::AwaitReady);
        if (target && !peer.conn->IsClosing() && peer.info.peer_id != except_peer_id) {
            peer.conn->SendFrame(frame);
        }
    }
}

size_t CoopHost::ReadyOrJoiningCount() const {
    // +1: o proprio Host ocupa uma vaga.
    size_t count = 1;
    for (const auto& [key, peer] : peers_) {
        if (!peer.conn->IsClosing()) {
            ++count;
        }
    }
    return count;
}

} // namespace Draw::Coop
