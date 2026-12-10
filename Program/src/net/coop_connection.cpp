#include "coop_connection.hpp"

#include <QCoreApplication>
#include <QHostAddress>
#include <unordered_set>

namespace Draw::Coop {

namespace {
// Leitura em blocos: limita a memoria por chamada mesmo com o socket cheio.
constexpr qint64 kReadChunkBytes = 64 * 1024;
// Nagle + Delayed ACK seguram mensagens pequenas (Cursor, StrokePoints, Ping) por dezenas de ms.
constexpr int kTcpNoDelayEnabled = 1;
// Conexoes aposentadas ainda vivas (so na thread da UI). Se o processo terminar antes de o prazo
// vencer, a rotina de encerramento do QCoreApplication as destroi (nada fica para tras).
std::unordered_set<CoopConnection*> g_retiring;
bool g_post_routine_added = false;
// Verdadeiro durante a rotina de encerramento: o loop nao roda mais, deleteLater vazaria.
// (QCoreApplication::closingDown() so vira true DEPOIS das rotinas de encerramento.)
bool g_destroying_at_exit = false;

void DestroyRetired(CoopConnection* raw) {
    if (g_retiring.erase(raw) != 0) {
        delete raw;
    }
}

void DestroyAllRetired() {
    g_post_routine_added = false;   // o Qt descarta a lista de rotinas apos chama-las
    g_destroying_at_exit = true;
    while (!g_retiring.empty()) {
        DestroyRetired(*g_retiring.begin());
    }
    g_destroying_at_exit = false;
}
} // namespace

CoopConnection::CoopConnection(QTcpSocket* socket, FrameHandler on_frame, ClosedHandler on_closed)
    : socket_(socket), on_frame_(std::move(on_frame)), on_closed_(std::move(on_closed)) {
    since_connect_.start();
    last_frame_.start();
    last_activity_.start();
    // O Host entrega um socket JA conectado; o Cliente ainda vai chamar connectToHost(). Aplica
    // agora e de novo no connected, para cobrir os dois (a opção só vale com o descriptor ativo).
    auto enable_no_delay = [socket]() {
        socket->setSocketOption(QAbstractSocket::LowDelayOption, kTcpNoDelayEnabled);
    };
    enable_no_delay();
    QObject::connect(socket, &QTcpSocket::connected, socket, enable_no_delay);
    QObject::connect(socket, &QTcpSocket::readyRead, socket, [this]() { OnReadyRead(); });
    QObject::connect(socket, &QTcpSocket::disconnected, socket, [this]() { NotifyClosed(); });
    QObject::connect(socket, &QTcpSocket::errorOccurred, socket,
                     [this](QAbstractSocket::SocketError) { NotifyClosed(); });
    QObject::connect(socket, &QTcpSocket::bytesWritten, socket, [this](qint64) {
        last_activity_.restart();
        if (on_written_ && !closing_) {
            on_written_();
        }
    });
}

CoopConnection::~CoopConnection() {
    if (grace_timer_) {
        grace_timer_->stop();
        delete grace_timer_;
    }
    if (socket_) {
        socket_->disconnect();   // nenhum lambda com `this` sobrevive a este objeto
        socket_->abort();
        if (g_destroying_at_exit || QCoreApplication::closingDown()) {
            delete socket_;
        } else {
            socket_->deleteLater();
        }
    }
}

void CoopConnection::Send(MsgType type, const Bytes& payload) {
    if (closing_ || !socket_ || socket_->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    const Bytes frame = EncodeFrame(type, payload);
    ++frames_encoded_;
    socket_->write(reinterpret_cast<const char*>(frame.data()), static_cast<qint64>(frame.size()));
}

void CoopConnection::SendFrame(const Bytes& frame) {
    if (closing_ || !socket_ || socket_->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    socket_->write(reinterpret_cast<const char*>(frame.data()), static_cast<qint64>(frame.size()));
}

qint64 CoopConnection::BytesToWrite() const {
    return socket_ ? socket_->bytesToWrite() : 0;
}

void CoopConnection::Close(int grace_ms) {
    if (closing_) {
        return;
    }
    closing_ = true;
    if (!socket_ || closed_notified_) {
        return;
    }
    // Prazo para a fila de saida esvaziar. Sem ele, um par que parou de ler deixaria o socket em
    // ClosingState para sempre (conexao meio-aberta ocupando vaga).
    grace_timer_ = new QTimer(socket_);
    grace_timer_->setSingleShot(true);
    QObject::connect(grace_timer_, &QTimer::timeout, socket_, [this]() { OnGraceExpired(); });
    grace_timer_->start(grace_ms);
    socket_->disconnectFromHost();   // envia a fila pendente antes de fechar
}

void CoopConnection::Abort() {
    if (closed_notified_ || !socket_) {
        return;
    }
    closing_ = true;
    socket_->abort();
    NotifyClosed();
}

void CoopConnection::OnGraceExpired() {
    if (closed_notified_ || !socket_) {
        return;
    }
    socket_->abort();
    NotifyClosed();
}

QString CoopConnection::PeerAddress() const {
    return socket_ ? socket_->peerAddress().toString() : QString();
}

void CoopConnection::OnReadyRead() {
    while (!closing_ && socket_ && socket_->bytesAvailable() > 0) {
        const QByteArray chunk = socket_->read(kReadChunkBytes);
        decoder_.Feed(reinterpret_cast<const uint8_t*>(chunk.constData()),
                      static_cast<size_t>(chunk.size()));
        Frame frame;
        FrameDecoder::Result result;
        while (!closing_ && (result = decoder_.Next(frame)) == FrameDecoder::Result::FrameReady) {
            last_frame_.restart();
            last_activity_.restart();
            on_frame_(frame);
        }
        if (decoder_.HasError()) {
            // Fluxo corrompido: derruba sem entregar mais nada (ficha 16 §2).
            closing_ = true;
            socket_->abort();
            NotifyClosed();
            return;
        }
    }
}

void CoopConnection::NotifyClosed() {
    if (closed_notified_) {
        return;
    }
    closed_notified_ = true;
    closing_ = true;
    if (grace_timer_) {
        grace_timer_->stop();
    }
    if (on_closed_) {
        on_closed_();
    }
}

void RetireConnection(std::unique_ptr<CoopConnection> connection, int grace_ms) {
    if (!connection) {
        return;
    }
    CoopConnection* raw = connection.release();
    g_retiring.insert(raw);
    if (!g_post_routine_added) {
        qAddPostRoutine(DestroyAllRetired);
        g_post_routine_added = true;
    }
    // Destruicao sempre ADIADA: podemos estar dentro do laco de leitura desta conexao.
    auto destroy_later = [raw]() {
        QCoreApplication* app = QCoreApplication::instance();
        if (!app) {
            DestroyRetired(raw);   // processo encerrando: nao ha loop para adiar
            return;
        }
        QMetaObject::invokeMethod(app, [raw]() { DestroyRetired(raw); }, Qt::QueuedConnection);
    };
    raw->on_frame_ = [](const Frame&) {};
    raw->on_written_ = nullptr;
    if (raw->closed_notified_ || !raw->socket_) {
        raw->on_closed_ = nullptr;
        destroy_later();
        return;
    }
    raw->on_closed_ = destroy_later;
    if (raw->closing_) {
        // Ja estava fechando sem prazo proprio deste dono: garante um prazo.
        if (!raw->grace_timer_ && raw->socket_) {
            raw->closing_ = false;
            raw->Close(grace_ms);
        }
        return;
    }
    raw->Close(grace_ms);
}

size_t RetiringConnectionCount() noexcept {
    return g_retiring.size();
}

} // namespace Draw::Coop
