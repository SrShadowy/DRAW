// CoopHost: entrada na sala (snapshot). Separado de coop_host.cpp (teto G5).
//
// A copia do documento e feita na thread da UI (DeepCopyCanvas, rapida); serializar e calcular o
// CRC — o caro — vai para um worker. O envio e em FLUXO, guiado pelos bytes drenados do socket
// (contrapressao): a fila de saida nao cresce sem limite nem trava a UI com um documento grande.

#include "coop_host.hpp"

#include "../core/canvas/canvas_snapshot.hpp"
#include "../io/draw_io.hpp"
#include "net_text.hpp"

#include <QCoreApplication>
#include <QPointer>
#include <QThreadPool>
#include <zlib.h>

namespace Draw::Coop {

namespace {

// Teto da fila de saida durante o snapshot: o resto espera o socket drenar.
constexpr qint64 kSnapshotHighWaterBytes = 4 * 1024 * 1024;

uint32_t SnapshotCrc32(const Bytes& bytes) {
    return static_cast<uint32_t>(crc32(0L, bytes.data(), static_cast<uInt>(bytes.size())));
}

} // namespace

void CoopHost::StartSnapshot(uint64_t key, Peer& peer) {
    PrepareSnapshot(peer);
    emit networkNotice(NetworkNoticeKind::Loading,
                       NetText::tr("Preparando sala para %1...")
                           .arg(QString::fromStdString(peer.info.nick)),
                       -1);
    SerializeSnapshot({{key, peer.snapshot->id}});
}

void CoopHost::PrepareSnapshot(Peer& peer) {
    peer.snapshot = std::make_unique<SnapshotSend>();
    peer.snapshot->id = ++next_snapshot_id_;
    if (authority_) {
        authority_->NoteDocumentSent();   // o documento vai com os traços abertos como estão agora
        // Estado da sala no MESMO instante da copia: o que mudar depois vai pela fila de edicoes.
        peer.snapshot->has_room_state = true;
        peer.snapshot->base_seq = authority_->LastSeq();
        peer.snapshot->mode = authority_->Mode();
        peer.snapshot->owners = authority_->OwnersTable();
        peer.snapshot->versions = authority_->VersionsTable();
    }
}

void CoopHost::SerializeSnapshot(std::vector<std::pair<uint64_t, uint64_t>> targets) {
    if (!config_.document) {
        // Sala so de presenca (C1) com snapshot customizado: sincrono, sem documento para copiar.
        auto data = std::make_shared<const Bytes>(config_.snapshot_provider());
        const uint32_t crc = SnapshotCrc32(*data);
        for (const auto& [key, id] : targets) {
            OnSnapshotSerialized(key, id, data, crc);
        }
        return;
    }

    std::shared_ptr<const Canvas> copy = DeepCopyCanvas(*config_.document);
    QPointer<CoopHost> self(this);
    QThreadPool::globalInstance()->start([self, targets = std::move(targets), copy]() {
        auto data = std::make_shared<Bytes>();
        if (!copy || !IsOk(DrawIO::SaveToBuffer(*copy, *data))) {
            data->clear();
        }
        const uint32_t crc = SnapshotCrc32(*data);
        QCoreApplication* app = QCoreApplication::instance();
        if (!app) {
            return;   // processo encerrando
        }
        QMetaObject::invokeMethod(app, [self, targets, data, crc]() {
            for (const auto& [key, id] : targets) {
                if (self) {
                    self->OnSnapshotSerialized(key, id, data, crc);
                }
            }
        }, Qt::QueuedConnection);
    });
}

void CoopHost::OnSnapshotSerialized(uint64_t key, uint64_t snapshot_id, std::shared_ptr<const Bytes> data,
                                    uint32_t crc) {
    const auto it = peers_.find(key);
    if (it == peers_.end() || it->second.conn->IsClosing() || !it->second.snapshot ||
        it->second.snapshot->id != snapshot_id) {
        return;   // saiu, ou o documento foi trocado, enquanto o worker serializava
    }
    Peer& peer = it->second;
    if (data->empty()) {
        Reject(peer, RejectReason::ProtocolError, "falha ao preparar o documento");
        return;
    }
    if (data->size() > kMaxSnapshotBytes) {
        Reject(peer, RejectReason::ProtocolError, "documento grande demais para a sala");
        return;
    }
    peer.snapshot->data = std::move(data);
    peer.snapshot->crc = crc;
    peer.snapshot->last_percent = 0;
    const QString nick = QString::fromStdString(peer.info.nick);
    emit networkNotice(NetworkNoticeKind::Progress,
                       FormatSnapshotProgress(NetText::tr("Enviando para ") + nick, 0,
                                              peer.snapshot->data->size()),
                       0);
    peer.conn->Send(MsgType::SnapshotBegin,
                    Encode(SnapshotBeginMsg{peer.snapshot->data->size(), crc, peer.snapshot->base_seq, sheet_origin_}));
    peer.conn->SetWrittenHandler([this, key]() { PumpSnapshot(key); });
    PumpSnapshot(key);
}

void CoopHost::PumpSnapshot(uint64_t key) {
    const auto it = peers_.find(key);
    if (it == peers_.end() || !it->second.snapshot || !it->second.snapshot->data ||
        it->second.conn->IsClosing()) {
        return;
    }
    Peer& peer = it->second;
    SnapshotSend& send = *peer.snapshot;
    const Bytes& data = *send.data;
    while (send.offset < data.size() && peer.conn->BytesToWrite() < kSnapshotHighWaterBytes) {
        const size_t len = std::min<size_t>(kMaxFramePayload, data.size() - send.offset);
        const auto begin = data.begin() + static_cast<std::ptrdiff_t>(send.offset);
        peer.conn->Send(MsgType::SnapshotChunk, Bytes(begin, begin + static_cast<std::ptrdiff_t>(len)));
        send.offset += len;
    }
    int percent = 0;
    const QString text = FormatSnapshotProgress(
        NetText::tr("Enviando para ") + QString::fromStdString(peer.info.nick),
        send.offset, data.size(), &percent);
    if (percent != send.last_percent || send.offset == data.size()) {
        send.last_percent = percent;
        emit networkNotice(NetworkNoticeKind::Progress, text, percent);
    }
    if (send.offset == data.size()) {
        FinishSnapshot(peer);
    }
}

void CoopHost::FinishSnapshot(Peer& peer) {
    peer.conn->SetWrittenHandler(nullptr);
    peer.conn->Send(MsgType::SnapshotEnd);
    const QString nick = QString::fromStdString(peer.info.nick);
    std::unique_ptr<SnapshotSend> send = std::move(peer.snapshot);
    if (send->has_room_state) {
        // Daqui em diante é o fluxo confiável deste participante (F35): contado e guardado até o Ack.
        SendReliable(peer, MsgType::RoomSettings, Encode(RoomSettingsMsg{send->mode}));
        SendReliable(peer, MsgType::LayerOwners, Encode(send->owners));
        for (size_t i = 0; i < send->versions.size(); i += kMaxDeltaTilesPerMsg) {
            const size_t end = std::min(send->versions.size(), i + kMaxDeltaTilesPerMsg);
            const auto first = send->versions.begin();
            SendReliable(peer, MsgType::TileVersions,
                         Encode(TileVersionsMsg{{first + static_cast<std::ptrdiff_t>(i),
                                                 first + static_cast<std::ptrdiff_t>(end)}}));
        }
    }
    for (const std::shared_ptr<const Bytes>& frame : send->queued_edits) {
        SendReliable(peer, frame);
    }
    emit networkNotice(NetworkNoticeKind::Ok,
                       NetText::tr("Sala enviada para %1!").arg(nick), -1);
}

} // namespace Draw::Coop
