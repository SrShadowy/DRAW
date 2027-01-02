#pragma once

// O servidor de salas de mentira dos testes: fala o contrato v1 (docs/CONTRATO.md do draw_server) em
// 127.0.0.1, sem limites nem prazos. Serve também para cortar conexões e responder fora do combinado.

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QtEndian>
#include <algorithm>
#include <functional>

namespace DrawTest {

// Uma conexão WebSocket do lado do servidor.
class ServerSocket : public QObject {
public:
    explicit ServerSocket(QTcpSocket* socket, std::function<void(ServerSocket*)> on_ready)
        : socket_(socket), on_ready_(std::move(on_ready)) {
        socket->setParent(this);
        connect(socket, &QTcpSocket::readyRead, this, [this]() { Pump(); });
        connect(socket, &QTcpSocket::disconnected, this, [this]() {
            if (on_closed) {
                on_closed();
            }
            deleteLater();
        });
    }

    void SendText(const QJsonObject& message) {
        SendFrame(0x81, QJsonDocument(message).toJson(QJsonDocument::Compact));
    }
    void SendFrame(quint8 first, const QByteArray& payload) { socket_->write(Frame(first, payload)); }
    // Os bytes de um quadro, para juntar vários numa escrita só.
    static QByteArray Frame(quint8 first, const QByteArray& payload) {
        QByteArray header(1, static_cast<char>(first));
        if (payload.size() < 126) {
            header += static_cast<char>(payload.size());
        } else if (payload.size() <= 0xFFFF) {
            header += static_cast<char>(126);
            QByteArray length(2, '\0');
            qToBigEndian(static_cast<quint16>(payload.size()), length.data());
            header += length;
        } else {
            header += static_cast<char>(127);
            QByteArray length(8, '\0');
            qToBigEndian(static_cast<quint64>(payload.size()), length.data());
            header += length;
        }
        return header + payload;
    }
    void SendRaw(const QByteArray& bytes) { socket_->write(bytes); }
    static QByteArray Goodbye(int code) {
        return Frame(0x81, QJsonDocument(QJsonObject{{"type", "goodbye"}, {"code", code}}).toJson(QJsonDocument::Compact));
    }
    // Como o servidor atrás do Render: a despedida em texto chega, o Close não.
    void SayGoodbye(int code) { socket_->write(Goodbye(code)); }
    void Close() {
        if (swallow_close) {
            return;
        }
        SendFrame(0x88, QByteArray("\x03\xE8", 2));
        socket_->disconnectFromHost();
    }
    void Cut() { socket_->abort(); }
    [[nodiscard]] qint64 Waiting() const { return socket_->bytesToWrite(); }

    QString path;
    std::function<void(const QJsonObject&)> on_text;
    std::function<void(const QByteArray&)> on_binary;
    std::function<void()> on_closed;
    bool swallow_close = false;   // o intermediário da hospedagem: o Close do servidor não sai
    bool client_closed = false;   // o cliente mandou o Close dele
    int pongs = 0;
    qint64 largest_message = 0;

private:
    void Pump() {
        buffer_ += socket_->readAll();
        if (path.isEmpty()) {
            const qsizetype end = buffer_.indexOf("\r\n\r\n");
            if (end < 0) {
                return;
            }
            const QList<QByteArray> lines = buffer_.left(end).split('\n');
            path = QString::fromLatin1(lines.front().split(' ').value(1));
            QByteArray key;
            for (const QByteArray& line : lines) {
                if (line.toLower().startsWith("sec-websocket-key:")) {
                    key = line.mid(line.indexOf(':') + 1).trimmed();
                }
            }
            buffer_.remove(0, end + 4);
            accept_key = QCryptographicHash::hash(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11",
                                                  QCryptographicHash::Sha1).toBase64();
            on_ready_(this);
        }
        QPointer<ServerSocket> alive(this);
        while (alive && NextFrame()) {
        }
    }
    bool NextFrame() {
        if (buffer_.size() < 2) {
            return false;
        }
        const quint8 opcode = static_cast<quint8>(buffer_[0]) & 0x0F;
        quint64 size = static_cast<quint8>(buffer_[1]) & 0x7F;
        qsizetype at = 2;
        const qsizetype extra = size == 126 ? 2 : (size == 127 ? 8 : 0);
        if (buffer_.size() < at + extra + 4) {
            return false;
        }
        if (size == 126) {
            size = qFromBigEndian<quint16>(buffer_.constData() + at);
        } else if (size == 127) {
            size = qFromBigEndian<quint64>(buffer_.constData() + at);
        }
        at += extra;
        const QByteArray mask = buffer_.mid(at, 4);
        at += 4;
        if (static_cast<quint64>(buffer_.size() - at) < size) {
            return false;
        }
        QByteArray payload = buffer_.mid(at, static_cast<qsizetype>(size));
        for (qsizetype i = 0; i < payload.size(); ++i) {
            payload[i] = static_cast<char>(payload[i] ^ mask[i % 4]);
        }
        buffer_.remove(0, at + static_cast<qsizetype>(size));
        if (opcode == 0x1 && on_text) {
            on_text(QJsonDocument::fromJson(payload).object());
        } else if (opcode == 0x2 && on_binary) {
            largest_message = std::max<qint64>(largest_message, payload.size());
            on_binary(payload);
        } else if (opcode == 0xA) {
            ++pongs;
        } else if (opcode == 0x8) {
            client_closed = true;
            swallow_close = false;   // daqui é o cliente que fecha, e esse passa
            Close();
            return false;
        }
        return true;
    }

public:
    QByteArray accept_key;
    void Accept() {
        socket_->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                       "Sec-WebSocket-Accept: " + accept_key + "\r\n\r\n");
    }

private:
    QTcpSocket* socket_;
    std::function<void(ServerSocket*)> on_ready_;
    QByteArray buffer_;
};

class FakeRoomServer : public QObject {
public:
    FakeRoomServer() {
        connect(&server_, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket* socket = server_.nextPendingConnection()) {
                new ServerSocket(socket, [this](ServerSocket* ready) { Route(ready); });
            }
        });
        listening = server_.listen(QHostAddress::LocalHost);
    }
    ~FakeRoomServer() override { server_.disconnect(this); }

    [[nodiscard]] QUrl Url() const { return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(server_.serverPort())); }

    bool listening = false;
    QPointer<ServerSocket> host;       // o controle da sala
    QPointer<ServerSocket> guest;      // a última conversa aberta, dos dois lados
    QPointer<ServerSocket> channel;
    QJsonObject last_create;
    QJsonObject last_join;
    QJsonObject last_channel;
    bool behind_proxy = false;         // engole o Close do servidor
    bool silent = false;               // aceita a conexão e não responde (dormindo)
    bool broken = false;               // responde erro ao /health
    QByteArray health_body = "ok";
    int health_checks = 0;
    int creates = 0;
    int closes = 0;                    // salas que o anfitrião mandou fechar
    int largest_message = 0;
    QString refuse_host;               // responde este erro a quem cria sala
    QString refuse_guest;
    QByteArray http_refusal;           // responde isto no lugar do WebSocket
    QByteArray list_json = R"({"version":1,"rooms":[]})";

private:
    void Route(ServerSocket* socket) {
        if (socket->path == QStringLiteral("/health")) {
            ++health_checks;
            if (broken) {
                socket->SendRaw("HTTP/1.1 503 Service Unavailable\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
            } else if (!silent) {
                socket->SendRaw("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " +
                                QByteArray::number(health_body.size()) + "\r\n\r\n" + health_body);
            }
            return;
        }
        if (socket->path == QStringLiteral("/hostings")) {
            socket->SendRaw("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
                            QByteArray::number(list_json.size()) + "\r\n\r\n" + list_json);
            return;
        }
        if (!http_refusal.isEmpty()) {
            socket->SendRaw("HTTP/1.1 " + http_refusal + "\r\nContent-Length: 0\r\n\r\n");
            return;
        }
        socket->Accept();
        socket->swallow_close = behind_proxy;
        if (socket->path == QStringLiteral("/host")) {
            socket->on_text = [this, socket](const QJsonObject& message) { OnHost(socket, message); };
        } else if (socket->path == QStringLiteral("/join")) {
            socket->on_text = [this, socket](const QJsonObject& message) { OnJoin(socket, message); };
        } else if (socket->path == QStringLiteral("/channel")) {
            socket->on_text = [this, socket](const QJsonObject& message) { OnChannel(socket, message); };
        }
    }
    void OnHost(ServerSocket* socket, const QJsonObject& message) {
        if (message["type"] == QStringLiteral("create")) {
            ++creates;
            last_create = message;
            if (!refuse_host.isEmpty()) {
                Refuse(socket, refuse_host);
                return;
            }
            host = socket;
            socket->SendText({{"type", "created"}, {"id", "KXPT7M2Q"}, {"owner_key", "chave"}});
        } else if (message["type"] == QStringLiteral("close")) {
            ++closes;
            socket->Close();
        }
    }
    void OnJoin(ServerSocket* socket, const QJsonObject& message) {
        last_join = message;
        if (!refuse_guest.isEmpty() || message["id"] != QStringLiteral("KXPT7M2Q") || !host) {
            Refuse(socket, refuse_guest.isEmpty() ? QStringLiteral("room_not_found") : refuse_guest);
            return;
        }
        const QString ticket = QString::number(++next_ticket_);
        guests_[ticket] = socket;
        host->SendText({{"type", "knock"}, {"ticket", ticket}, {"visitor", "visita"}});
    }
    void OnChannel(ServerSocket* socket, const QJsonObject& message) {
        last_channel = message;
        channel = socket;
        guest = guests_.take(message["ticket"].toString());
        if (!guest) {
            Refuse(channel, QStringLiteral("ticket_invalid"));
            return;
        }
        Join(guest, channel);
        Join(channel, guest);
        channel->SendText({{"type", "ready"}});
        guest->SendText({{"type", "ready"}});
    }
    void Join(ServerSocket* from, const QPointer<ServerSocket>& to) {
        from->on_binary = [this, to](const QByteArray& bytes) {
            largest_message = std::max(largest_message, static_cast<int>(bytes.size()));
            if (to) {
                to->SendFrame(0x82, bytes);
            }
        };
        from->on_closed = [to]() {
            if (to) {
                to->on_closed = nullptr;
                to->Close();
            }
        };
    }
    static void Refuse(ServerSocket* socket, const QString& code) {
        socket->SendText({{"type", "error"}, {"code", code}, {"message", "recusado"}});
        socket->Close();
    }

    QTcpServer server_;
    QMap<QString, QPointer<ServerSocket>> guests_;
    int next_ticket_ = 0;
};

} // namespace DrawTest
