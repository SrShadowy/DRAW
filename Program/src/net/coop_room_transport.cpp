#include "coop_room_transport.hpp"

#include "coop_room_server.hpp"

#include <utility>

namespace Draw::Coop {

RoomTransport* RoomTransport::ForGuest(const QUrl& server, const QString& room_id) {
    return new RoomTransport(RoomSocketUrl(server, QStringLiteral("/join")),
                             {{"type", "join"}, {"version", kRoomContractVersion}, {"id", room_id}, {"goodbye", true}},
                             {});
}

RoomTransport* RoomTransport::ForHost(const QUrl& server, const QString& ticket, const QString& visitor) {
    return new RoomTransport(RoomSocketUrl(server, QStringLiteral("/channel")),
                             {{"type", "channel"}, {"ticket", ticket}, {"goodbye", true}}, visitor);
}

RoomTransport::RoomTransport(const QUrl& url, QJsonObject request, QString visitor)
    : link_(url), request_(std::move(request)), visitor_(std::move(visitor)) {
    connect(&link_, &WebSocketLink::Opened, this, [this]() { link_.SendText(EncodeRoomMessage(request_)); });
    connect(&link_, &WebSocketLink::TextReceived, this, &RoomTransport::OnText);
    connect(&link_, &WebSocketLink::ReadyRead, this, &CoopTransport::ReadyRead);
    connect(&link_, &WebSocketLink::Written, this, &CoopTransport::Written);
    connect(&link_, &WebSocketLink::Closed, this, &CoopTransport::Closed);
}

void RoomTransport::Open() {
    link_.Open();
}

void RoomTransport::OnText(const QByteArray& text) {
    const QJsonObject message = DecodeRoomMessage(text);
    if (!ready_ && message["type"] == QStringLiteral("ready")) {
        ready_ = true;
        emit Opened();
        return;
    }
    if (IsGoodbye(message)) {
        link_.HangUp();   // fim comum: o último binário pode ter vindo grudado e ainda precisa ser lido
        return;
    }
    // Recusa, ou texto fora de hora: depois do "pronto" o contrato só permite binário e a despedida.
    error_code_ = ready_ ? QStringLiteral("bad_request") : message["code"].toString(QStringLiteral("bad_request"));
    link_.Abort();
}

QString RoomTransport::FailureReason() const {
    if (ready_) {
        return {};   // a conversa começou: se caiu, é uma queda comum
    }
    const QString code = error_code_.isEmpty() ? RoomErrorFromHttp(link_.HttpStatus()) : error_code_;
    return code.isEmpty() ? link_.ErrorText() : DescribeRoomError(code);
}

} // namespace Draw::Coop
