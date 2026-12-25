// CoopHost: heartbeat, Ping/Pong e telemetria de RTT (F14). Separado de coop_host.cpp (teto G5).

#include "coop_host.hpp"

#include "../core/canvas/canvas.hpp"
#include "net_text.hpp"

namespace Draw::Coop {

void CoopHost::HandlePong(Peer& peer, const Frame& frame) {
    const auto pong = DecodePing(frame.payload);
    if (peer.stage != Stage::Ready || !pong || !peer.awaiting_pong ||
        pong->token != peer.pending_ping_token) {
        return;
    }
    peer.awaiting_pong = false;
    const qint64 rtt = peer.ping_rtt_timer.elapsed();
    peer.last_rtt_ms = static_cast<int>(rtt);
    emit networkLatencyUpdated(MaxPeerRttMs(), -1);
    const QString nick = QString::fromStdString(peer.info.nick);
    if (rtt >= config_.timeouts.slow_rtt_ms) {
        peer.net_degraded = true;
        emit networkNotice(NetworkNoticeKind::Slow,
                           NetText::tr("Conexão lenta com %1 (%2 ms)").arg(nick).arg(rtt), -1);
    } else if (peer.net_degraded) {
        peer.net_degraded = false;
        emit networkNotice(NetworkNoticeKind::Ok,
                           NetText::tr("Conexão com %1 normalizada (%2 ms)").arg(nick).arg(rtt), -1);
    }
}

void CoopHost::SendPingProbe(Peer& peer) {
    if (!peer.conn || peer.stage != Stage::Ready || peer.awaiting_pong) {
        return;   // nao empilha um segundo ping enquanto o primeiro nao respondeu
    }
    peer.pending_ping_token = ++ping_token_;
    peer.ping_rtt_timer.restart();
    peer.awaiting_pong = true;
    peer.conn->Send(MsgType::Ping, Encode(PingMsg{peer.pending_ping_token}));
}

int CoopHost::MaxPeerRttMs() const noexcept {
    int max_rtt = -1;
    for (const auto& [key, peer] : peers_) {
        if (peer.stage == Stage::Ready && !peer.conn->IsClosing() && peer.last_rtt_ms >= 0) {
            max_rtt = std::max(max_rtt, peer.last_rtt_ms);
        }
    }
    return max_rtt;
}

bool CoopHost::CutIfBacklogged(Peer& peer) {
    // Uma edição honesta pode trocar a folha inteira de uma vez: o teto cresce com ela.
    constexpr size_t kSheetsAllowed = 2;
    size_t limit = config_.max_backlog_bytes;
    if (config_.document) {
        const auto tiles_along = [](int32_t px) {
            return static_cast<size_t>((px + Tile::SIZE - 1) / Tile::SIZE);
        };
        limit += kSheetsAllowed * Tile::BYTE_SIZE * tiles_along(config_.document->Width()) *
                 tiles_along(config_.document->Height());
    }
    const size_t queued = peer.snapshot ? peer.snapshot->queued_bytes : 0;
    if (static_cast<size_t>(peer.conn->BytesToWrite()) + queued <= limit) {
        return false;
    }
    // Reenviar a mesma fila na volta estouraria o teto outra vez: ele volta pelo documento inteiro,
    // que sai em doses.
    peer.link.outbox.DropStored();
    peer.conn->Abort();   // sem prazo: esvaziar a fila é justamente o que ele não faz
    return true;
}

void CoopHost::OnHeartbeat() {
    for (auto& [key, peer] : peers_) {
        if (peer.conn->IsClosing() || CutIfBacklogged(peer)) {
            continue;
        }
        // Handshake: relogio desde a CONEXAO (mandar PING sem autenticar nao segura a vaga).
        // Entrando: prazo de snapshot sobre ATIVIDADE (bytes drenados contam; carregar o documento
        // pode levar mais que o idle). Pronto: idle sobre atividade.
        const bool handshaking = (peer.stage == Stage::AwaitHello || peer.stage == Stage::AwaitAuth);
        const bool joining = (peer.stage == Stage::AwaitReady);
        const bool expired = handshaking
            ? peer.conn->MsSinceConnect() > config_.timeouts.handshake_ms
            : peer.conn->MsSinceLastActivity() >
                  (joining ? config_.timeouts.snapshot_ms : config_.timeouts.idle_ms);
        if (expired) {
            if (handshaking || config_.timeouts.resume_window_ms <= 0) {
                Reject(peer, RejectReason::Timeout);
            } else {
                // Já é participante: a conexão morreu, mas ele pode voltar. Fecha sem recusar.
                peer.conn->Close(config_.timeouts.close_grace_ms);
            }
            continue;
        }
        if (peer.stage == Stage::Ready) {
            const qint64 idle_ms = peer.conn->MsSinceLastActivity();
            const QString nick = QString::fromStdString(peer.info.nick);
            if (config_.timeouts.idle_ms > config_.timeouts.stall_warning_ms &&
                idle_ms >= config_.timeouts.stall_warning_ms) {
                peer.net_degraded = true;
                constexpr int kMsPerSec = 1000;
                const int secs = static_cast<int>(idle_ms / kMsPerSec);
                emit networkNotice(NetworkNoticeKind::Unstable,
                                   NetText::tr("Conexão de %1 instável (%2s)...").arg(nick).arg(secs), -1);
            } else if (peer.conn->BytesToWrite() >= static_cast<qint64>(kBackpressureWarningBytes)) {
                peer.net_degraded = true;
                emit networkNotice(NetworkNoticeKind::Slow,
                                   NetText::tr("Envio lento para %1...").arg(nick), -1);
            }
            SendPingProbe(peer);
        }
    }
    ExpireSuspendedPeers();
}


} // namespace Draw::Coop
