#include "coop_tcp_transport.hpp"

#include <utility>

namespace Draw::Coop {

namespace {
// Nagle + Delayed ACK seguram mensagens pequenas (Cursor, StrokePoints, Ping) por dezenas de ms.
constexpr int kTcpNoDelayEnabled = 1;
// Teto do buffer de envio do sistema (o Linux reserva o dobro do pedido). Sem ele o sistema aceita
// megabytes numa conexão lenta e nada passa à frente deles. O preço: a vazão não passa de
// (este buffer / ida e volta da conexão) — com 60 ms de ida e volta, perto de 1 a 2 MB/s, o que
// também vale para o documento enviado a quem entra na sala.
constexpr int kSendBufferBytes = 64 * 1024;
} // namespace

void ApplyCoopSocketOptions(QAbstractSocket& socket) {
    socket.setSocketOption(QAbstractSocket::LowDelayOption, kTcpNoDelayEnabled);
    // Desde a conexão: aplicado só depois (quando o participante fica pronto), o sistema ainda
    // deixou passar de uma vez mais de 1 MB à frente do cursor (medido com coop_slow_link_probe).
    socket.setSocketOption(QAbstractSocket::SendBufferSizeSocketOption, kSendBufferBytes);
}

TcpTransport::TcpTransport(QString host, uint16_t port) : TcpTransport(new QTcpSocket()) {
    host_ = std::move(host);
    port_ = port;
}

TcpTransport::TcpTransport(QTcpSocket* socket) : socket_(socket) {
    // O QTcpServer é PAI dos sockets aceitos e os apagaria junto com ele — inclusive os aposentados,
    // ainda enviando o REJECT(HostClosed).
    socket_->setParent(this);
    // As opções só valem com o descritor ativo: agora para o socket aceito, e no connected para quem
    // ainda vai conectar.
    ApplyCoopSocketOptions(*socket_);
    connect(socket_, &QTcpSocket::connected, this, [this]() {
        ApplyCoopSocketOptions(*socket_);
        emit Opened();
    });
    connect(socket_, &QTcpSocket::readyRead, this, &CoopTransport::ReadyRead);
    connect(socket_, &QTcpSocket::bytesWritten, this, &CoopTransport::Written);
    connect(socket_, &QTcpSocket::disconnected, this, &CoopTransport::Closed);
    connect(socket_, &QTcpSocket::errorOccurred, this, &CoopTransport::Closed);
}

void TcpTransport::Open() {
    socket_->connectToHost(host_, port_);
}

bool TcpTransport::IsOpen() const {
    return socket_->state() == QAbstractSocket::ConnectedState;
}

void TcpTransport::Write(const char* data, qint64 size) {
    socket_->write(data, size);
}

qint64 TcpTransport::BytesToWrite() const {
    return socket_->bytesToWrite();
}

QByteArray TcpTransport::Read(qint64 max_bytes) {
    return socket_->read(max_bytes);
}

qint64 TcpTransport::BytesAvailable() const {
    return socket_->bytesAvailable();
}

void TcpTransport::SetReadBufferBytes(qint64 bytes) {
    socket_->setReadBufferSize(bytes);
}

void TcpTransport::Finish() {
    socket_->disconnectFromHost();   // envia a fila pendente antes de fechar
}

void TcpTransport::Abort() {
    socket_->abort();
}

QString TcpTransport::PeerKey() const {
    bool is_v4 = false;
    const quint32 v4 = socket_->peerAddress().toIPv4Address(&is_v4);
    return is_v4 ? QHostAddress(v4).toString() : socket_->peerAddress().toString();
}

TcpListener::TcpListener(QHostAddress address, uint16_t port) : address_(std::move(address)), port_(port) {
    connect(&server_, &QTcpServer::newConnection, this, &CoopListener::Arrived);
}

bool TcpListener::Listen(QString& error) {
    if (server_.listen(address_, port_)) {
        return true;
    }
    error = server_.errorString();
    return false;
}

bool TcpListener::IsListening() const {
    return server_.isListening();
}

void TcpListener::Close() {
    server_.close();
}

CoopTransport* TcpListener::TakePending() {
    QTcpSocket* socket = server_.nextPendingConnection();
    return socket ? new TcpTransport(socket) : nullptr;
}

uint16_t TcpListener::Port() const {
    return server_.serverPort();
}

} // namespace Draw::Coop
