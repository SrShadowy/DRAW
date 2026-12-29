// CoopHost: de onde chegam os convidados — a porta desta máquina ou o servidor de salas (F66).

#include "coop_host.hpp"
#include "net_text.hpp"

#include <algorithm>

namespace Draw::Coop {

bool CoopHost::OpenListener(QString& error) {
    if (IsOnline()) {
        OnlineRoomInfo info;
        info.name = QString::fromStdString(config_.room_name);
        info.host = QString::fromStdString(config_.nick);
        info.capacity = static_cast<int>(config_.max_peers);
        info.locked = !config_.password.empty();
        info.listed = config_.listed;
        auto online = std::make_unique<RoomListener>(config_.room_server, std::move(info));
        connect(online.get(), &RoomListener::RoomReady, this, &CoopHost::OnRoomReady);
        connect(online.get(), &RoomListener::Interrupted, this, [this]() {
            emit networkNotice(NetworkNoticeKind::Unstable,
                               NetText::tr("O servidor de salas caiu. Quem já entrou continua; tentando voltar..."), -1);
            emit roomServerLost();
        });
        // Adiado: EndRoom não pode mexer no RoomListener que ainda está emitindo.
        connect(online.get(), &RoomListener::Failed, this, &CoopHost::OnOnlineRoomFailed, Qt::QueuedConnection);
        listener_ = std::move(online);
    } else {
        listener_ = std::make_unique<TcpListener>(config_.bind_address, config_.port);
    }
    connect(listener_.get(), &CoopListener::Arrived, this, &CoopHost::OnNewConnection);
    QString reason;
    if (listener_->Listen(reason)) {
        return true;
    }
    error = IsOnline() ? reason
                       : NetText::tr("Não foi possível abrir a porta ") + QString::number(config_.port) + ": " + reason;
    return false;
}

uint16_t CoopHost::ServerPort() const {
    const auto* tcp = qobject_cast<const TcpListener*>(listener_.get());
    return tcp ? tcp->Port() : 0;
}

QString CoopHost::RoomId() const {
    const auto* online = qobject_cast<const RoomListener*>(listener_.get());
    return online ? online->RoomId() : QString();
}

void CoopHost::OnRoomReady(const QString& room_id) {
    const bool back = !announced_room_id_.isEmpty();
    announced_room_id_ = room_id;
    if (back) {
        emit networkNotice(NetworkNoticeKind::Ok, NetText::tr("De volta ao servidor de salas."), -1);
    }
    emit inviteReady(room_id);
}

void CoopHost::OnOnlineRoomFailed(const QString& reason) {
    EndRoom(reason);
}

} // namespace Draw::Coop
