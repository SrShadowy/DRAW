#include "coop_web_socket.hpp"

#include "coop_tcp_transport.hpp"
#include "net_text.hpp"

#include <QCryptographicHash>
#include <QPointer>
#include <QRandomGenerator>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace Draw::Coop {

namespace {
// A hospedagem grátis dorme e leva perto de um minuto para acordar.
constexpr int kOpenTimeoutMs = 90 * 1000;
constexpr int kHttpSwitchingProtocols = 101;
constexpr qint64 kMaxResponseHeaderBytes = 16 * 1024;
constexpr qint64 kMaxTextBytes = 64 * 1024;
constexpr qint64 kMaxControlBytes = 125;
constexpr qint64 kMaxMessageBytes = 64 * 1024;   // o maior binário que o contrato aceita
constexpr int kKeyBytes = 16;
constexpr size_t kMaskBytes = 4;
constexpr quint16 kCloseNormal = 1000;
// Cabeçalho do quadro: bits do primeiro e do segundo byte, e os tamanhos que avisam um campo maior.
constexpr quint8 kFinBit = 0x80;
constexpr quint8 kReservedBits = 0x70;
constexpr quint8 kOpcodeBits = 0x0F;
constexpr quint8 kMaskBit = 0x80;
constexpr quint8 kLengthBits = 0x7F;
constexpr quint8 kLength16 = 126;
constexpr quint8 kLength64 = 127;
constexpr qint64 kBaseHeaderBytes = 2;

constexpr char kAcceptGuid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";   // fixo, da RFC 6455

QByteArray HeaderValue(const QList<QByteArray>& lines, const QByteArray& name) {
    for (const QByteArray& line : lines) {
        const qsizetype colon = line.indexOf(':');
        if (colon > 0 && line.left(colon).trimmed().compare(name, Qt::CaseInsensitive) == 0) {
            return line.mid(colon + 1).trimmed();
        }
    }
    return {};
}
} // namespace

WebSocketLink::WebSocketLink(QUrl url, QObject* parent) : QObject(parent), url_(std::move(url)) {
    open_timer_.setSingleShot(true);
    connect(&open_timer_, &QTimer::timeout, this,
            [this]() { Fail(NetText::tr("O servidor de salas demorou demais para responder.")); });
    connect(&socket_, &QSslSocket::connected, this, [this]() {
        ApplyCoopSocketOptions(socket_);
        if (url_.scheme() != QStringLiteral("wss")) {
            SendHandshake();
        }
    });
    connect(&socket_, &QSslSocket::encrypted, this, &WebSocketLink::SendHandshake);
    connect(&socket_, &QSslSocket::readyRead, this, &WebSocketLink::Pump);
    connect(&socket_, &QSslSocket::bytesWritten, this, &WebSocketLink::Written);
    connect(&socket_, &QSslSocket::encryptedBytesWritten, this, &WebSocketLink::Written);
    connect(&socket_, &QSslSocket::disconnected, this, &WebSocketLink::OnSocketEnded);
    connect(&socket_, &QSslSocket::errorOccurred, this, [this]() {
        if (error_.isEmpty()) {
            error_ = socket_.errorString();
        }
        OnSocketEnded();
    });
}

void WebSocketLink::Open() {
    if (stage_ != Stage::Idle) {
        return;
    }
    constexpr quint16 kHttpPort = 80;
    constexpr quint16 kHttpsPort = 443;
    stage_ = Stage::Connecting;
    open_timer_.start(kOpenTimeoutMs);
    if (url_.scheme() == QStringLiteral("wss")) {
        // Certificado inválido derruba a conexão: ninguém chama ignoreSslErrors.
        socket_.connectToHostEncrypted(url_.host(), static_cast<quint16>(url_.port(kHttpsPort)));
    } else {
        socket_.connectToHost(url_.host(), static_cast<quint16>(url_.port(kHttpPort)));
    }
}

void WebSocketLink::SendHandshake() {
    if (stage_ != Stage::Connecting) {
        return;
    }
    stage_ = Stage::Handshake;
    std::array<quint32, kKeyBytes / sizeof(quint32)> random{};
    QRandomGenerator::system()->fillRange(random.data(), static_cast<qsizetype>(random.size()));
    key_ = QByteArray(reinterpret_cast<const char*>(random.data()), kKeyBytes).toBase64();
    QByteArray host = url_.host(QUrl::FullyEncoded).toLatin1();
    if (host.contains(':')) {
        host = '[' + host + ']';   // IPv6
    }
    if (url_.port() > 0) host += ':' + QByteArray::number(url_.port());
    socket_.write("GET " + url_.path(QUrl::FullyEncoded).toLatin1() + " HTTP/1.1\r\nHost: " + host +
                  "\r\nUser-Agent: DRAW\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                  "Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " + key_ + "\r\n\r\n");
}

bool WebSocketLink::ReadHandshake() {
    const QByteArray seen = socket_.peek(kMaxResponseHeaderBytes);
    const qsizetype end = seen.indexOf("\r\n\r\n");
    if (end < 0) {
        if (seen.size() >= kMaxResponseHeaderBytes) {
            Fail(NetText::tr("O servidor de salas respondeu algo inesperado."));
        }
        return false;
    }
    constexpr qsizetype kBlankLine = 4;
    socket_.skip(end + kBlankLine);
    const QList<QByteArray> lines = seen.left(end).split('\n');
    const QList<QByteArray> status = lines.front().simplified().split(' ');
    const int code = status.size() > 1 ? status[1].toInt() : 0;
    if (code != kHttpSwitchingProtocols) {
        http_status_ = code;
        Fail(NetText::tr("O servidor de salas recusou a conexão (HTTP %1).").arg(code));
        return false;
    }
    const QByteArray expected = QCryptographicHash::hash(key_ + kAcceptGuid, QCryptographicHash::Sha1).toBase64();
    if (HeaderValue(lines, "Sec-WebSocket-Accept") != expected) {
        Fail(NetText::tr("O servidor de salas respondeu algo inesperado."));
        return false;
    }
    open_timer_.stop();
    stage_ = Stage::Open;
    return true;
}

void WebSocketLink::SendFrame(Opcode opcode, const char* data, qint64 size) {
    std::array<char, kBaseHeaderBytes + sizeof(quint64) + kMaskBytes> header{};
    size_t used = 0;
    header[used++] = static_cast<char>(kFinBit | static_cast<quint8>(opcode));
    if (size < kLength16) {
        header[used++] = static_cast<char>(kMaskBit | static_cast<quint8>(size));
    } else if (size <= 0xFFFF) {
        header[used++] = static_cast<char>(kMaskBit | kLength16);
        qToBigEndian(static_cast<quint16>(size), header.data() + used);
        used += sizeof(quint16);
    } else {
        header[used++] = static_cast<char>(kMaskBit | kLength64);
        qToBigEndian(static_cast<quint64>(size), header.data() + used);
        used += sizeof(quint64);
    }
    const quint32 random = QRandomGenerator::global()->generate();
    std::array<char, kMaskBytes> mask{};
    qToBigEndian(random, mask.data());
    std::copy(mask.begin(), mask.end(), header.begin() + static_cast<std::ptrdiff_t>(used));
    used += kMaskBytes;

    QByteArray frame(static_cast<qsizetype>(used) + size, Qt::Uninitialized);
    char* out = frame.data();
    std::copy_n(header.data(), used, out);
    out += used;
    for (qint64 i = 0; i < size; ++i) {
        out[i] = static_cast<char>(data[i] ^ mask[static_cast<size_t>(i) % kMaskBytes]);
    }
    socket_.write(frame);
}

void WebSocketLink::SendText(const QByteArray& text) {
    if (stage_ == Stage::Open) {
        SendFrame(Opcode::Text, text.constData(), text.size());
    }
}

void WebSocketLink::SendBinary(const char* data, qint64 size) {
    if (stage_ != Stage::Open) {
        return;
    }
    for (qint64 at = 0; at < size; at += kMaxMessageBytes) {
        SendFrame(Opcode::Binary, data + at, std::min(kMaxMessageBytes, size - at));
    }
}

qint64 WebSocketLink::BytesToWrite() const {
    return socket_.bytesToWrite() + socket_.encryptedBytesToWrite();
}

QByteArray WebSocketLink::Read(qint64 max_bytes) {
    const QByteArray out = incoming_.left(max_bytes);
    incoming_.remove(0, out.size());
    // Abriu espaço: o que esperava no socket pode entrar.
    if (socket_.bytesAvailable() > 0) {
        SchedulePump();
    }
    return out;
}

void WebSocketLink::SetReadBufferBytes(qint64 bytes) {
    read_limit_ = bytes;
    socket_.setReadBufferSize(bytes);
    SchedulePump();
}

void WebSocketLink::SchedulePump() {
    if (!pump_scheduled_) {
        pump_scheduled_ = true;
        QMetaObject::invokeMethod(this, [this]() {
            pump_scheduled_ = false;
            Pump();
        }, Qt::QueuedConnection);
    }
}

void WebSocketLink::Pump() {
    const QPointer<WebSocketLink> alive(this);   // quem ouve os sinais pode apagar este objeto
    if (stage_ == Stage::Handshake && ReadHandshake()) {
        emit Opened();
    }
    if (alive && (stage_ == Stage::Open || stage_ == Stage::Closing)) {
        PumpFrames();
    }
    if (alive && socket_ended_) {
        End();
    }
}

void WebSocketLink::PumpFrames() {
    const QPointer<WebSocketLink> alive(this);
    bool got_data = false;
    while (alive && (stage_ == Stage::Open || stage_ == Stage::Closing)) {
        if (!in_frame_ && !ReadHeader()) {
            break;
        }
        const bool control = frame_ == Opcode::Close || frame_ == Opcode::Ping || frame_ == Opcode::Pong;
        if (!(control ? ReadControl() : ReadContent(got_data))) {
            break;
        }
    }
    if (alive && got_data) {
        emit ReadyRead();
    }
}

bool WebSocketLink::ReadHeader() {
    const QByteArray start = socket_.peek(kBaseHeaderBytes + static_cast<qint64>(sizeof(quint64)));
    if (start.size() < kBaseHeaderBytes) {
        return false;
    }
    const auto first = static_cast<quint8>(start[0]);
    const auto second = static_cast<quint8>(start[1]);
    const quint8 short_length = second & kLengthBits;
    qint64 header_bytes = kBaseHeaderBytes;
    if (short_length == kLength16) {
        header_bytes += sizeof(quint16);
    } else if (short_length == kLength64) {
        header_bytes += sizeof(quint64);
    }
    if (start.size() < header_bytes) {
        return false;
    }
    quint64 length = short_length;
    if (short_length == kLength16) {
        length = qFromBigEndian<quint16>(start.constData() + kBaseHeaderBytes);
    } else if (short_length == kLength64) {
        length = qFromBigEndian<quint64>(start.constData() + kBaseHeaderBytes);
    }

    const auto opcode = static_cast<Opcode>(first & kOpcodeBits);
    const bool last = (first & kFinBit) != 0;
    const bool control = opcode == Opcode::Close || opcode == Opcode::Ping || opcode == Opcode::Pong;
    const bool starts = opcode == Opcode::Text || opcode == Opcode::Binary;
    const bool continues = opcode == Opcode::Continuation;
    // Servidor não mascara; controle é curto e inteiro; mensagem nova só depois do fim da anterior.
    const bool valid = (first & kReservedBits) == 0 && (second & kMaskBit) == 0 &&
                       length <= static_cast<quint64>(std::numeric_limits<qint64>::max()) &&
                       ((control && last && length <= static_cast<quint64>(kMaxControlBytes)) ||
                        (starts && !in_message_) || (continues && in_message_));
    if (!valid) {
        Fail(NetText::tr("O servidor de salas respondeu algo inesperado."));
        return false;
    }
    socket_.skip(header_bytes);
    frame_ = opcode;
    payload_left_ = static_cast<qint64>(length);
    in_frame_ = true;
    if (!control) {
        frame_is_last_ = last;
        in_message_ = true;
        if (starts) {
            message_ = opcode;
        }
    }
    return true;
}

bool WebSocketLink::ReadControl() {
    if (socket_.bytesAvailable() < payload_left_) {
        return false;
    }
    const QByteArray payload = socket_.read(payload_left_);
    in_frame_ = false;
    if (frame_ == Opcode::Ping && stage_ == Stage::Open) {
        SendFrame(Opcode::Pong, payload.constData(), payload.size());
    } else if (frame_ == Opcode::Close) {
        if (stage_ == Stage::Open) {
            SendFrame(Opcode::Close, payload.constData(), std::min<qint64>(payload.size(), sizeof(quint16)));
        }
        stage_ = Stage::Closing;
        socket_ended_ = true;   // depois da despedida não vem mais nada
        socket_.disconnectFromHost();
        return false;
    }
    return true;
}

bool WebSocketLink::ReadContent(bool& got_data) {
    qint64 room = payload_left_;
    // Já nos despedindo, ninguém lê: o que chega é jogado fora, para a despedida da outra ponta passar.
    const bool discard = stage_ == Stage::Closing;
    if (message_ == Opcode::Binary && read_limit_ > 0 && !socket_ended_ && !discard) {
        room = std::min(room, read_limit_ - incoming_.size());
        if (room <= 0 && payload_left_ > 0) {
            return false;   // cheio: fica no socket, e o TCP segura quem manda
        }
    }
    if (payload_left_ > 0) {
        const QByteArray part = socket_.read(room);
        if (part.isEmpty()) {
            return false;
        }
        payload_left_ -= part.size();
        if (message_ == Opcode::Text) {
            text_ += part;
        } else if (!discard) {
            incoming_ += part;
            got_data = true;
        }
    }
    if (text_.size() > kMaxTextBytes) {
        Fail(NetText::tr("O servidor de salas respondeu algo inesperado."));
        return false;
    }
    if (payload_left_ > 0) {
        return true;
    }
    in_frame_ = false;
    if (frame_is_last_) {
        in_message_ = false;
        if (message_ == Opcode::Text) {
            emit TextReceived(std::exchange(text_, {}));
        }
    }
    return true;
}

void WebSocketLink::OnSocketEnded() {
    socket_ended_ = true;
    Pump();   // o que chegou antes do fim ainda vale
}

void WebSocketLink::Fail(const QString& error) {
    if (stage_ == Stage::Closed) {
        return;
    }
    error_ = error;
    Abort();
}

void WebSocketLink::End() {
    if (stage_ == Stage::Closed) {
        return;
    }
    stage_ = Stage::Closed;
    open_timer_.stop();
    emit Closed();
}

void WebSocketLink::Finish() {
    if (stage_ == Stage::Closing) return;
    if (stage_ != Stage::Open) return Abort();
    std::array<char, sizeof(quint16)> code{};
    qToBigEndian(kCloseNormal, code.data());
    SendFrame(Opcode::Close, code.data(), code.size());
    stage_ = Stage::Closing;
    socket_.flush();
    SchedulePump();   // o que estava retido pelo teto de leitura não pode esconder a resposta
}

void WebSocketLink::Abort() {
    if (stage_ == Stage::Closed) {
        return;
    }
    stage_ = Stage::Closed;   // antes do abort: ele emite disconnected
    open_timer_.stop();
    socket_.abort();
    emit Closed();
}

} // namespace Draw::Coop
