// CoopHost: queda e retomada de conexão (F35). Separado de coop_host.cpp (teto G5).
//
// Quem cai sem se despedir não sai da sala na hora: fica suspenso (mesmo id, mesmas camadas, mesmo
// desfazer, traço pela metade intacto) até voltar ou o prazo vencer. Enquanto isso as edições dos
// outros continuam entrando na fila confiável dele. Na volta (Resume + prova de senha) cada lado
// reenvia só o que o outro não recebeu; se a fila dele estourou, vai o documento inteiro.

#include "coop_host.hpp"
#include "coop_auth.hpp"
#include "net_text.hpp"

#include <algorithm>

namespace Draw::Coop {

void CoopHost::DebugDropPeer(uint16_t peer_id) {
    for (auto& [key, peer] : peers_) {
        if (peer.info.peer_id == peer_id && peer.stage != Stage::AwaitHello && peer.conn) {
            peer.conn->Abort();
            return;
        }
    }
}

void CoopHost::DebugForgetResendHistory(uint16_t peer_id) {
    const auto suspended = suspended_.find(peer_id);
    if (suspended != suspended_.end()) {
        suspended->second.link.outbox.DropStored();
    }
    for (auto& [key, peer] : peers_) {
        if (peer.info.peer_id == peer_id && peer.stage != Stage::AwaitHello) {
            peer.link.outbox.DropStored();
        }
    }
}

size_t CoopHost::PendingResendFrames(uint16_t peer_id) const noexcept {
    const auto suspended = suspended_.find(peer_id);
    if (suspended != suspended_.end()) {
        return suspended->second.link.outbox.PendingFrames();
    }
    for (const auto& [key, peer] : peers_) {
        if (peer.info.peer_id == peer_id && peer.stage != Stage::AwaitHello) {
            return peer.link.outbox.PendingFrames();
        }
    }
    return 0;
}

void CoopHost::Drop(uint64_t key) {
    // Adiado: este metodo pode ser chamado de dentro do laco de leitura da propria conexao.
    QMetaObject::invokeMethod(this, [this, key]() {
        auto it = peers_.find(key);
        if (it == peers_.end()) {
            return;
        }
        const Peer& peer = it->second;
        // Caiu sem se despedir e sem ser recusado: fica na sala à espera da volta.
        const bool authenticated = (peer.stage == Stage::AwaitReady || peer.stage == Stage::Ready);
        if (authenticated && !peer.sent_bye && !peer.final_close && server_.isListening() &&
            config_.timeouts.resume_window_ms > 0) {
            SuspendPeer(it);
            return;
        }
        const bool was_ready = InRoom(peer);
        const bool announce_loss = !peer.sent_bye && server_.isListening();
        const uint16_t peer_id = peer.info.peer_id;
        const QString nick = QString::fromStdString(peer.info.nick);
        peers_.erase(it);
        if (was_ready) {
            FinalizePeerLeft(peer_id, nick, announce_loss);
        }
    }, Qt::QueuedConnection);
}

void CoopHost::FinalizePeerLeft(uint16_t peer_id, const QString& nick, bool announce_loss) {
    OnPeerLeftDocument(peer_id);
    Broadcast(MsgType::PeerLeft, Encode(PeerLeftMsg{peer_id}), peer_id, /*include_joining=*/true);
    if (announce_loss) {
        emit networkNotice(NetworkNoticeKind::Disconnected,
                           NetText::tr("%1 perdeu a conexão.").arg(nick), -1);
    }
    emit networkLatencyUpdated(MaxPeerRttMs(), -1);
    emit remotePeerLeft(peer_id);
    emit peersChanged();
}

void CoopHost::SuspendPeer(std::map<uint64_t, Peer>::iterator it) {
    Peer& peer = it->second;
    SuspendedPeer suspended;
    suspended.info = peer.info;
    suspended.link = std::move(peer.link);
    suspended.link.ack_due = false;
    suspended.since_ms = uptime_.elapsed();
    suspended.was_ready = InRoom(peer);
    suspended.needs_document = (peer.stage != Stage::Ready);
    const uint16_t peer_id = suspended.info.peer_id;
    const bool was_ready = suspended.was_ready;
    const QString nick = QString::fromStdString(suspended.info.nick);
    peers_.erase(it);
    suspended_[peer_id] = std::move(suspended);
    if (!was_ready) {
        return;   // caiu ainda recebendo o documento: os outros nem o viram entrar
    }
    Broadcast(MsgType::PeerLink, Encode(PeerLinkMsg{peer_id, false}), peer_id, /*include_joining=*/true);
    emit networkNotice(NetworkNoticeKind::Reconnecting,
                       NetText::tr("%1 caiu, reconectando...").arg(nick), -1);
    emit networkLatencyUpdated(MaxPeerRttMs(), -1);
    emit remotePeerLink(peer_id, false);
}

void CoopHost::ExpireSuspendedPeers() {
    const qint64 now_ms = uptime_.elapsed();
    for (auto it = suspended_.begin(); it != suspended_.end();) {
        if (now_ms - it->second.since_ms < config_.timeouts.resume_window_ms) {
            ++it;
            continue;
        }
        const uint16_t peer_id = it->first;
        const bool was_ready = it->second.was_ready;
        const QString nick = QString::fromStdString(it->second.info.nick);
        it = suspended_.erase(it);
        if (was_ready) {
            FinalizePeerLeft(peer_id, nick, /*announce_loss=*/true);
        }
    }
}

size_t CoopHost::ParticipantCount() const {
    // +1: o proprio Host. Conta quem já se autenticou e quem caiu e ainda pode voltar.
    size_t count = 1 + suspended_.size();
    for (const auto& [key, peer] : peers_) {
        const bool authenticated = (peer.stage == Stage::AwaitReady || peer.stage == Stage::Ready);
        if (authenticated && !peer.conn->IsClosing()) {
            ++count;
        }
    }
    return count;
}

bool CoopHost::NickInUse(const std::string& nick, const Peer* except) const {
    if (nick == config_.nick) {
        return true;
    }
    for (const auto& [peer_id, suspended] : suspended_) {
        if (suspended.info.nick == nick) {
            return true;
        }
    }
    return std::any_of(peers_.begin(), peers_.end(), [&nick, except](const auto& entry) {
        const Peer& p = entry.second;
        return &p != except && p.stage != Stage::AwaitHello && !p.conn->IsClosing() && p.info.nick == nick;
    });
}

// --- Fluxo confiável ---------------------------------------------------------------------------

void CoopHost::SendReliable(Peer& peer, const SharedFrame& frame) {
    // Estourar o teto só tira deste participante a chance de retomar daqui: a conexão viva segue.
    (void)peer.link.outbox.Push(frame);
    if (peer.conn && !peer.conn->IsClosing()) {
        peer.conn->SendFrame(frame);
    }
}

void CoopHost::SendReliable(Peer& peer, MsgType type, const Bytes& payload) {
    SendReliable(peer, std::make_shared<const Bytes>(EncodeFrame(type, payload)));
}

bool CoopHost::IsRepeatedRequest(Peer& peer, uint32_t client_ref) {
    // Os pedidos de um participante saem com client_ref crescente: um que não passa do maior já
    // visto é o mesmo pedido chegando de novo. 0 = sem referência (não dá para comparar).
    if (client_ref == 0) {
        return false;
    }
    if (client_ref <= peer.link.last_request_ref) {
        return true;
    }
    peer.link.last_request_ref = client_ref;
    return false;
}

void CoopHost::NoteReliableFrame(Peer& peer) {
    ++peer.link.rx_count;
    peer.link.ack_due = true;
    if (!ack_timer_.isActive()) {
        ack_timer_.start(config_.timeouts.ack_delay_ms);
    }
}

void CoopHost::SendPendingAcks() {
    for (auto& [key, peer] : peers_) {
        if (!peer.link.ack_due || peer.stage != Stage::Ready || peer.conn->IsClosing()) {
            continue;
        }
        peer.link.ack_due = false;
        peer.link.rx_acked = peer.link.rx_count;
        peer.conn->Send(MsgType::Ack, Encode(AckMsg{peer.link.rx_count}));
    }
}

void CoopHost::HandleAck(Peer& peer, const Frame& frame) {
    if (peer.stage == Stage::AwaitReady) {
        return;   // confirma o fluxo do documento anterior, que já recomeçou (F44d)
    }
    const auto ack = DecodeAck(frame.payload);
    if (peer.stage != Stage::Ready || !ack || !peer.link.outbox.Acknowledge(ack->received)) {
        Reject(peer, RejectReason::ProtocolError, "confirmacao fora da faixa");
    }
}

// --- Retomada ----------------------------------------------------------------------------------

uint16_t CoopHost::FindSessionByToken(const Nonce& token, const std::string& nick,
                                      const Peer* except) const {
    for (const auto& [peer_id, suspended] : suspended_) {
        if (suspended.link.session_token == token && suspended.info.nick == nick) {
            return peer_id;
        }
    }
    // A conexão antiga pode ainda parecer viva deste lado (o convidado percebeu a queda primeiro).
    for (const auto& [key, peer] : peers_) {
        const bool authenticated = (peer.stage == Stage::AwaitReady || peer.stage == Stage::Ready);
        if (&peer != except && authenticated && !peer.final_close &&
            peer.link.session_token == token && peer.info.nick == nick) {
            return peer.info.peer_id;
        }
    }
    return 0;
}

void CoopHost::HandleResume(Peer& peer, const Frame& frame) {
    const auto resume = DecodeResume(frame.payload);
    if (peer.stage != Stage::AwaitHello || !resume) {
        Reject(peer, RejectReason::ProtocolError);
        return;
    }
    if (resume->app_version != config_.app_version) {
        Reject(peer, RejectReason::VersionMismatch);
        return;
    }
    // O token só identifica a sessão: a prova de senha vem a seguir, como numa entrada nova.
    const uint16_t target = FindSessionByToken(resume->session_token, resume->nick, &peer);
    if (target == 0) {
        // Sessão desconhecida ou vencida: segue como entrada nova, com as mesmas regras do Hello.
        if (NickInUse(resume->nick)) {
            Reject(peer, RejectReason::BadNickname, "apelido em uso");
            return;
        }
        if (ParticipantCount() >= config_.max_peers) {
            Reject(peer, RejectReason::RoomFull);
            return;
        }
    }
    peer.resume_peer_id = target;
    peer.resume_received = resume->received;
    peer.info.nick = resume->nick;
    peer.client_nonce = resume->client_nonce;
    peer.host_nonce = RandomNonce();
    peer.stage = Stage::AwaitAuth;
    peer.conn->Send(MsgType::Challenge, Encode(ChallengeMsg{peer.host_nonce, config_.room_name}));
}

bool CoopHost::ResumeSession(uint64_t key, Peer& peer) {
    const uint16_t peer_id = peer.resume_peer_id;
    const auto suspended = suspended_.find(peer_id);
    // Conexão antiga ainda aberta (o convidado percebeu a queda primeiro): esta a substitui.
    const auto old = std::find_if(peers_.begin(), peers_.end(), [&](const auto& entry) {
        const Peer& p = entry.second;
        return &p != &peer && p.info.peer_id == peer_id && !p.final_close &&
               (p.stage == Stage::AwaitReady || p.stage == Stage::Ready);
    });
    if (suspended == suspended_.end() && old == peers_.end()) {
        return false;
    }
    const bool from_suspended = (suspended != suspended_.end());
    LinkState& saved = from_suspended ? suspended->second.link : old->second.link;
    const bool needs_document = from_suspended ? suspended->second.needs_document
                                               : (old->second.stage != Stage::Ready);
    // Com o documento inteiro a caminho o fluxo recomeça: a contagem dele é do fluxo anterior.
    if (!needs_document && peer.resume_received > saved.outbox.SentCount()) {
        // Diz ter recebido mais do que foi enviado: número fora da faixa. A sessão fica como está.
        Reject(peer, RejectReason::ProtocolError, "confirmacao fora da faixa");
        return true;
    }
    const bool was_ready = from_suspended ? suspended->second.was_ready
                                          : InRoom(old->second);
    peer.info = from_suspended ? suspended->second.info : old->second.info;
    peer.link = std::move(saved);
    peer.link.ack_due = false;
    peer.resume_peer_id = 0;
    if (from_suspended) {
        suspended_.erase(suspended);
    } else {
        old->second.final_close = true;
        old->second.stage = Stage::AwaitHello;   // o Drop dela só a remove, sem efeito na sala
        old->second.snapshot.reset();
        old->second.conn->Abort();
    }

    const uint64_t received_by_guest = peer.resume_received;
    const bool incremental = was_ready && !needs_document && peer.link.outbox.CanResendAfter(received_by_guest);
    ResumedMsg resumed;
    resumed.received = peer.link.rx_count;
    resumed.snapshot = !incremental;
    resumed.document_replaced = peer.link.document_replaced;
    resumed.peers = Peers();
    resumed.peers.push_back(peer.info);
    peer.link.rx_acked = peer.link.rx_count;
    if (!incremental) {
        // Não há mais como completar o que ele perdeu: documento inteiro, fluxo novo.
        peer.stage = Stage::AwaitReady;
        peer.resumed = was_ready;
        peer.link.outbox.Reset();
        peer.conn->Send(MsgType::Resumed, Encode(resumed));
        StartSnapshot(key, peer);
        return true;
    }
    peer.stage = Stage::Ready;
    (void)peer.link.outbox.Acknowledge(received_by_guest);
    peer.conn->Send(MsgType::Resumed, Encode(resumed));
    peer.link.outbox.ForEachAfter(received_by_guest, [&peer](const SharedFrame& frame) {
        peer.conn->SendFrame(frame);
    });
    SendOfflinePeersTo(peer);
    Broadcast(MsgType::PeerLink, Encode(PeerLinkMsg{peer_id, true}), peer_id, /*include_joining=*/true);
    emit networkNotice(NetworkNoticeKind::Ok,
                       NetText::tr("%1 reconectou.").arg(QString::fromStdString(peer.info.nick)), -1);
    emit remotePeerLink(peer_id, true);
    SendPingProbe(peer);
    return true;
}

void CoopHost::SendOfflinePeersTo(Peer& peer) {
    for (const auto& [peer_id, suspended] : suspended_) {
        if (suspended.was_ready) {
            peer.conn->Send(MsgType::PeerLink, Encode(PeerLinkMsg{peer_id, false}));
        }
    }
}

} // namespace Draw::Coop
