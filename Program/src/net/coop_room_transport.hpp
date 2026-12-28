#pragma once

#include "coop_transport.hpp"
#include "coop_web_socket.hpp"

#include <QJsonObject>

namespace Draw::Coop {

// Um lado de uma conversa que passa pelo servidor de salas: faz o pedido, espera o "pronto" e dali
// em diante é um fio de bytes até a outra ponta.
class RoomTransport final : public CoopTransport {
public:
    // Convidado: entra na sala do convite.
    [[nodiscard]] static RoomTransport* ForGuest(const QUrl& server, const QString& room_id);
    // Anfitrião: atende quem bateu na porta. `visitor` identifica a pessoa sem revelar o IP.
    [[nodiscard]] static RoomTransport* ForHost(const QUrl& server, const QString& ticket, const QString& visitor);

    void Open() override;
    [[nodiscard]] bool IsOpen() const override { return ready_ && link_.IsOpen(); }
    void Write(const char* data, qint64 size) override { link_.SendBinary(data, size); }
    [[nodiscard]] qint64 BytesToWrite() const override { return link_.BytesToWrite(); }
    [[nodiscard]] QByteArray Read(qint64 max_bytes) override { return link_.Read(max_bytes); }
    [[nodiscard]] qint64 BytesAvailable() const override { return link_.BytesAvailable(); }
    void SetReadBufferBytes(qint64 bytes) override { link_.SetReadBufferBytes(bytes); }
    void Finish() override { link_.Finish(); }
    void Abort() override { link_.Abort(); }
    [[nodiscard]] QString PeerKey() const override { return visitor_; }
    [[nodiscard]] QString FailureReason() const override;

private:
    RoomTransport(const QUrl& url, QJsonObject request, QString visitor);
    void OnText(const QByteArray& text);

    WebSocketLink link_;
    QJsonObject request_;
    QString visitor_;
    QString error_code_;
    bool ready_ = false;
};

} // namespace Draw::Coop
