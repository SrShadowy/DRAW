// CoopHost: mudar o tamanho do canvas da sala (F44d). Separado de coop_host.cpp (teto G5).
//
// Só o anfitrião muda. O resultado não é refeito em cada ponta: todos recebem o documento inteiro de
// novo, pelo mesmo caminho da entrada e da volta de uma queda (F35), então o canvas termina igual por
// construção. O que estava a caminho falava do documento antigo e é descartado nos dois sentidos.

#include "coop_host.hpp"

namespace Draw::Coop {

bool CoopHost::ResizeDocument(int32_t width, int32_t height, CanvasAnchor anchor, double dpi) {
    if (!authority_ || !IsActive() || width < kMinCanvasDimensionPx || width > kMaxCanvasDimensionPx ||
        height < kMinCanvasDimensionPx || height > kMaxCanvasDimensionPx) {
        return false;
    }
    emit documentAboutToReload();   // a UI encerra o traço do próprio anfitrião pelo caminho normal
    authority_->CloseRemoteStrokes();
    Canvas& canvas = *config_.document;
    const auto [shift_x, shift_y] = CanvasResizeShift(canvas.Width(), canvas.Height(), width, height, anchor);
    if (!IsOk(canvas.ResizeCanvas(width, height, anchor))) {
        return false;
    }
    sheet_origin_.x += shift_x;
    sheet_origin_.y += shift_y;
    canvas.SetDPI(dpi);
    authority_->RestartDocument();
    host_undo_ = CoopUndoUnits{};
    host_redo_ = CoopUndoUnits{};
    host_join_next_ = false;
    SendResizedDocument();
    emit documentReloaded();
    return true;
}

void CoopHost::RestartLink(LinkState& link) {
    link.outbox.Reset();
    link.rx_count = 0;
    link.rx_acked = 0;
    link.ack_due = false;
    link.partial_delta.reset();
    link.pending_points = {};
    link.ending_stroke.reset();
    link.document_replaced = true;
}

void CoopHost::SendResizedDocument() {
    std::vector<std::pair<uint64_t, uint64_t>> targets;
    for (auto& [key, peer] : peers_) {
        if (peer.final_close || (peer.stage != Stage::Ready && peer.stage != Stage::AwaitReady)) {
            continue;
        }
        if (peer.stage == Stage::Ready) {
            peer.reloading = true;
        } else if (!peer.snapshot) {
            ++peer.stale_readies;   // o documento antigo já foi inteiro: o Ready dele ainda vem
        }
        peer.stage = Stage::AwaitReady;
        peer.awaiting_pong = false;
        RestartLink(peer.link);
        if (peer.conn->IsClosing()) {
            peer.snapshot.reset();   // caindo: se voltar, a retomada manda o documento
            continue;
        }
        peer.conn->SetWrittenHandler(nullptr);
        peer.conn->Send(MsgType::DocumentReset);
        PrepareSnapshot(peer);
        targets.emplace_back(key, peer.snapshot->id);
    }
    for (auto& [peer_id, suspended] : suspended_) {
        RestartLink(suspended.link);
        suspended.needs_document = true;
    }
    if (!targets.empty()) {
        SerializeSnapshot(std::move(targets));
    }
}

} // namespace Draw::Coop
