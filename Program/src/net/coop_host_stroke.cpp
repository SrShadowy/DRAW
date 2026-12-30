// CoopHost: o traço de um convidado, refeito em fatias. Um pincel pesado leva segundos para pintar o que
// chega num quadro só; pintado de uma vez, a janela do anfitrião parava. Cada fatia devolve a vez ao laço
// de eventos, e a conexão só lê o próximo quadro daquele participante quando não sobra nada.

#include "coop_host.hpp"

#include <QElapsedTimer>

namespace Draw::Coop {

bool CoopHost::PaintStrokeSlice(uint16_t peer_id, LinkState& link, TileList& dirty) {
    const StrokePointsMsg& pending = link.pending_points;
    QElapsedTimer slice;
    slice.start();
    while (slice.elapsed() < kReadSliceMs) {
        if (link.next_point < pending.points.size()) {
            const TileList step = authority_->AddRemotePoints(peer_id, pending, link.next_point++, 1);
            dirty.insert(dirty.end(), step.begin(), step.end());
        } else if (!link.ending_stroke || !authority_->StepRemoteStrokeEnd(peer_id, *link.ending_stroke, dirty)) {
            return true;
        }
    }
    return false;
}

bool CoopHost::ContinueStroke(Peer& peer) {
    LinkState& link = peer.link;
    if (link.pending_points.points.empty() && !link.ending_stroke) {
        return true;
    }
    const uint16_t peer_id = peer.info.peer_id;
    TileList dirty;
    const bool done = PaintStrokeSlice(peer_id, link, dirty);
    if (!dirty.empty()) {
        // A tela do anfitriao mostra o traco do convidado enquanto ele pinta.
        emit tilesChanged(authority_->RemoteStrokeLayer(peer_id), dirty);
    }
    if (!done) {
        return false;
    }
    link.pending_points = {};
    link.next_point = 0;
    if (const auto ending = std::exchange(link.ending_stroke, std::nullopt)) {
        if (const auto commit = authority_->EndRemoteStroke(peer_id, *ending)) {
            BroadcastCommit(*commit);
        }
    }
    return true;
}

} // namespace Draw::Coop
