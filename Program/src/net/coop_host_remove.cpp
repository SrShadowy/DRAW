// CoopHost: tirar alguém da sala e bloquear a entrada (F66). Separado de coop_host.cpp (teto G5).

#include "coop_host.hpp"

#include <algorithm>

namespace Draw::Coop {

bool CoopHost::RemovePeer(uint16_t peer_id, bool ban) {
    const auto expel = [this, peer_id, ban](const QString& peer_key, const Nonce& session, const QString& nick) {
        removed_sessions_.insert(session);
        if (ban) {
            room_bans_.insert(peer_key);
        }
        FinalizePeerLeft(peer_id, nick, /*announce_loss=*/false);
    };

    // Caiu e está voltando: sai já, e a volta dele recebe a recusa (HandleResume).
    if (const auto away = suspended_.find(peer_id); away != suspended_.end() && away->second.was_ready) {
        const SuspendedPeer gone = std::move(away->second);
        suspended_.erase(away);
        expel(gone.peer_key, gone.link.session_token, QString::fromStdString(gone.info.nick));
        return true;
    }

    const auto it = std::find_if(peers_.begin(), peers_.end(), [peer_id](const auto& entry) {
        const Peer& peer = entry.second;
        return peer.info.peer_id == peer_id && InRoom(peer) && !peer.conn->IsClosing();
    });
    if (it == peers_.end()) {
        return false;
    }
    Peer& peer = it->second;
    Reject(peer, ban ? RejectReason::Banned : RejectReason::Removed);
    // Para a sala ele saiu agora, sem esperar a conexão fechar: o Drop dela só a remove.
    peer.stage = Stage::AwaitHello;
    peer.snapshot.reset();
    expel(peer.peer_key, peer.link.session_token, QString::fromStdString(peer.info.nick));
    return true;
}

} // namespace Draw::Coop
