#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <optional>
#include <vector>

class QNetworkReply;

namespace Draw::Coop {

struct OnlineRoom {
    QString id;
    QString name;
    QString host;
    int people = 0;
    int capacity = 0;
    bool locked = false;
    int protocol = 0;

    [[nodiscard]] bool SameVersion() const noexcept;
    [[nodiscard]] bool IsFull() const noexcept { return people >= capacity; }
};

// Lê a resposta de /hostings. nullopt = não é uma lista; sala com campo inválido fica de fora.
[[nodiscard]] std::optional<std::vector<OnlineRoom>> ParseRoomList(const QByteArray& json);

// A lista de salas abertas do servidor.
class RoomDirectory final : public QObject {
    Q_OBJECT

public:
    explicit RoomDirectory(QUrl server, QObject* parent = nullptr);

    // Troca de servidor: a lista esvazia e a consulta que estava no ar é abandonada.
    void SetServer(const QUrl& server);
    [[nodiscard]] const QUrl& Server() const noexcept { return server_; }
    // Ignorado se já houver uma consulta no ar.
    void Refresh();
    [[nodiscard]] const std::vector<OnlineRoom>& Rooms() const noexcept { return rooms_; }

signals:
    void Updated();
    void Failed(const QString& reason);

private:
    void OnFinished(QNetworkReply& reply);

    QUrl server_;
    QNetworkAccessManager network_;
    QPointer<QNetworkReply> reply_;
    QByteArray etag_;
    std::vector<OnlineRoom> rooms_;
};

} // namespace Draw::Coop
