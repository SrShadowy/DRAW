#pragma once

#include "coop_transport.hpp"

#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <deque>

namespace Draw::Coop {

class RoomTransport;
class WebSocketLink;

// O que o servidor mostra da sala.
struct OnlineRoomInfo {
    QString name;
    QString host;
    int capacity = 0;
    bool locked = false;
    bool listed = true;
};

// Convidados que chegam pelo servidor de salas: mantém a sala aberta lá e atende cada um que bate.
// Se a ligação cair, volta com a chave de dono e recupera o mesmo convite; quem já entrou continua.
class RoomListener final : public CoopListener {
    Q_OBJECT

public:
    RoomListener(QUrl server, OnlineRoomInfo info);
    ~RoomListener() override;

    // Só começa: a sala existe quando chega RoomReady.
    [[nodiscard]] bool Listen(QString& error) override;
    [[nodiscard]] bool IsListening() const override { return listening_; }
    void Close() override;
    [[nodiscard]] CoopTransport* TakePending() override;

    [[nodiscard]] const QString& RoomId() const noexcept { return id_; }

signals:
    void RoomReady(const QString& room_id);   // na criação e a cada volta
    void Interrupted();                       // caiu e está tentando voltar
    void Failed(const QString& reason);       // desistiu; não aceita mais ninguém

private:
    void OpenControl();
    void OnText(const QByteArray& text);
    void OnControlClosed();
    void Answer(const QString& ticket, const QString& visitor);
    void GiveUp(const QString& reason);

    QUrl server_;
    OnlineRoomInfo info_;
    QPointer<WebSocketLink> control_;
    std::deque<QPointer<RoomTransport>> pending_;
    QTimer alive_timer_;
    QTimer retry_timer_;
    QElapsedTimer trying_since_;
    QString id_;
    QString owner_key_;
    QString refusal_;          // o código do erro que o servidor acabou de mandar
    int attempts_ = 0;
    bool listening_ = false;
    bool answered_someone_ = false;
};

} // namespace Draw::Coop
