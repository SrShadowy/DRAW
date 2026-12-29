// CoopHost: a entrada na sala (protocolo 15). Hello → Challenge → Auth provam a senha dos dois lados; dali
// em diante a conexão vai cifrada e o convidado diz quem é (Join) ou que está voltando (Resume).

#include "coop_auth.hpp"
#include "coop_host.hpp"

namespace Draw::Coop {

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
    const PakeExchange pake(PakeRole::Host, config_.password, hello->client_nonce);
    const auto keys = pake.Finish(hello->share);
    if (!keys) {
        Reject(peer, RejectReason::ProtocolError);
        return;
    }
    peer.keys = std::make_unique<SessionKeys>(*keys);
    peer.stage = Stage::AwaitAuth;
    peer.conn->Send(MsgType::Challenge, Encode(ChallengeMsg{pake.Share()}));
}

void CoopHost::HandleAuth(Peer& peer, const Frame& frame) {
    const auto auth = DecodeAuth(frame.payload);
    if (peer.stage != Stage::AwaitAuth || !auth || !peer.keys) {
        Reject(peer, RejectReason::ProtocolError);
        return;
    }
    if (!ProofEquals(peer.keys->guest_proof, auth->proof)) {
        const int fails = ++auth_failures_[peer.peer_key];
        if (fails >= kMaxAuthFailuresPerIp) {
            auth_bans_[peer.peer_key] = uptime_.elapsed() + kAuthBanDurationMs;
            auth_failures_.erase(peer.peer_key);
        }
        Reject(peer, RejectReason::WrongPassword);
        return;
    }
    auth_failures_.erase(peer.peer_key);
    peer.conn->Secure(peer.keys->host_to_guest, peer.keys->guest_to_host);
    peer.keys.reset();
    peer.stage = Stage::AwaitJoin;
}

void CoopHost::HandleJoin(uint64_t key, Peer& peer, const Frame& frame) {
    const auto join = DecodeJoin(frame.payload);
    if (peer.stage != Stage::AwaitJoin || !join) {
        Reject(peer, RejectReason::ProtocolError);
        return;
    }
    Admit(key, peer, join->nick);
}

void CoopHost::Admit(uint64_t key, Peer& peer, const std::string& nick) {
    // Aqui, e não na chegada: quem já estava na sala, na mesma internet do banido, volta de uma queda.
    if (room_bans_.contains(peer.peer_key)) {
        Reject(peer, RejectReason::Banned);
        return;
    }
    if (NickInUse(nick, &peer)) {
        Reject(peer, RejectReason::BadNickname, "apelido em uso");
        return;
    }
    // Quem caiu e ainda pode voltar ocupa a vaga dele.
    if (ParticipantCount() >= config_.max_peers) {
        Reject(peer, RejectReason::RoomFull);
        return;
    }
    peer.info.nick = nick;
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
    welcome.room_name = config_.room_name;
    peer.conn->Send(MsgType::Welcome, Encode(welcome));
    StartSnapshot(key, peer);
}

} // namespace Draw::Coop
