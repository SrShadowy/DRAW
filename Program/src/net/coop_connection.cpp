#include "coop_connection.hpp"

#include <QCoreApplication>
#include <QHostAddress>
#include <algorithm>
#include <unordered_set>

namespace Draw::Coop {

namespace {
// Leitura em blocos: limita a memoria por chamada mesmo com o socket cheio.
constexpr qint64 kReadChunkBytes = 64 * 1024;
// Lendo em fatias, o que o Qt guarda à espera da próxima; o resto fica com quem mandou.
constexpr qint64 kSlicedReadBufferBytes = 256 * 1024;
// Nagle + Delayed ACK seguram mensagens pequenas (Cursor, StrokePoints, Ping) por dezenas de ms.
constexpr int kTcpNoDelayEnabled = 1;
// Quanto pode ficar na fila do socket antes de os quadros comuns esperarem aqui. Um quadro urgente
// espera no máximo isto, mais o que o sistema já aceitou (kSendBufferBytes) e um quadro inteiro.
constexpr qint64 kSocketFeedBytes = 32 * 1024;
// Teto do buffer de envio do sistema (o Linux reserva o dobro do pedido). Sem ele o sistema aceita
// megabytes numa conexão lenta e nada passa à frente deles. O preço: a vazão não passa de
// (este buffer / ida e volta da conexão) — com 60 ms de ida e volta, perto de 1 a 2 MB/s, o que
// também vale para o documento enviado a quem entra na sala.
constexpr int kSendBufferBytes = 64 * 1024;
// Quadro comum maior que isto sai em pedaços deste tamanho.
constexpr size_t kFragmentBytes = 16 * 1024;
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
    read_timer_.setSingleShot(true);
    QObject::connect(&read_timer_, &QTimer::timeout, &read_timer_, [this]() { OnReadyRead(); });
    since_connect_.start();
    last_frame_.start();
    last_activity_.start();
    // O Host entrega um socket JA conectado; o Cliente ainda vai chamar connectToHost(). Aplica
    // agora e de novo no connected, para cobrir os dois (a opção só vale com o descriptor ativo).
    auto enable_no_delay = [socket]() {
        socket->setSocketOption(QAbstractSocket::LowDelayOption, kTcpNoDelayEnabled);
        // Desde a conexão: aplicado só depois (quando o participante fica pronto), o sistema ainda
        // deixou passar de uma vez mais de 1 MB à frente do cursor (medido com coop_slow_link_probe).
        socket->setSocketOption(QAbstractSocket::SendBufferSizeSocketOption, kSendBufferBytes);
    };
    enable_no_delay();
    QObject::connect(socket, &QTcpSocket::connected, socket, enable_no_delay);
    QObject::connect(socket, &QTcpSocket::readyRead, socket, [this]() { OnReadyRead(); });
    QObject::connect(socket, &QTcpSocket::disconnected, socket, [this]() { OnSocketClosed(); });
    QObject::connect(socket, &QTcpSocket::errorOccurred, socket,
                     [this](QAbstractSocket::SocketError) { OnSocketClosed(); });
    QObject::connect(socket, &QTcpSocket::bytesWritten, socket, [this](qint64) {
        last_activity_.restart();
        if (!closed_notified_) {
            FeedSocket();   // também fechando: o que espera precisa sair antes do fim
        }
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
    ++frames_encoded_;
    if (urgent_ && urgent_(type)) {
        WriteNow(EncodeFrame(type, payload));
        return;
    }
    Enqueue(std::make_shared<const Bytes>(EncodeFrame(type, payload)));
}

void CoopConnection::SendFrame(const SharedFrame& frame) {
    if (closing_ || !frame || !socket_ || socket_->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    if (urgent_ && urgent_(FrameTypeOf(*frame))) {
        WriteNow(*frame);
        return;
    }
    Enqueue(frame);
}

void CoopConnection::WriteNow(const Bytes& frame) {
    if (channel_) {
        // Aqui, e não na fila: o canal conta os quadros na ordem em que chegam ao socket.
        const Bytes sealed = channel_->Seal(frame);
        socket_->write(reinterpret_cast<const char*>(sealed.data()), static_cast<qint64>(sealed.size()));
        return;
    }
    socket_->write(reinterpret_cast<const char*>(frame.data()), static_cast<qint64>(frame.size()));
}

void CoopConnection::Secure(const SecretBytes& send_key, const SecretBytes& receive_key, bool allow_plain_reject) {
    channel_ = std::make_unique<SecureChannel>(send_key, receive_key);
    allow_plain_reject_ = allow_plain_reject;
}

void CoopConnection::Enqueue(SharedFrame frame) {
    waiting_bytes_ += static_cast<qint64>(frame->size());
    waiting_.push_back(std::move(frame));
    FeedSocket();   // socket com folga: sai na hora, como sempre saiu
}

void CoopConnection::FeedSocket(bool all) {
    while (socket_ && !waiting_.empty() && (all || socket_->bytesToWrite() < kSocketFeedBytes)) {
        const Bytes& frame = *waiting_.front();
        const size_t length = std::min(kFragmentBytes, frame.size() - front_sent_);
        const bool last = front_sent_ + length == frame.size();
        if (front_sent_ == 0 && last) {
            WriteNow(frame);   // quadro pequeno: vai inteiro
        } else {
            Bytes part;
            part.reserve(length + 1);
            part.push_back(last ? 1 : 0);
            const auto begin = frame.begin() + static_cast<std::ptrdiff_t>(front_sent_);
            part.insert(part.end(), begin, begin + static_cast<std::ptrdiff_t>(length));
            WriteNow(EncodeFrame(MsgType::Fragment, part));
        }
        waiting_bytes_ -= static_cast<qint64>(length);
        front_sent_ += length;
        if (last) {
            waiting_.pop_front();
            front_sent_ = 0;
        }
    }
}

void CoopConnection::RewriteWaiting(const std::function<SharedFrame(const SharedFrame&)>& fn) {
    std::deque<SharedFrame> kept;
    for (size_t i = 0; i < waiting_.size(); ++i) {
        SharedFrame& frame = waiting_[i];
        if (i == 0 && front_sent_ > 0) {
            kept.push_back(std::move(frame));   // já saiu um pedaço dele: tem de terminar
            continue;
        }
        SharedFrame next = fn(frame);
        waiting_bytes_ -= static_cast<qint64>(frame->size());
        if (next) {
            waiting_bytes_ += static_cast<qint64>(next->size());
            kept.push_back(std::move(next));
        }
    }
    waiting_ = std::move(kept);
}

bool CoopConnection::AcceptFragment(const Frame& fragment) {
    constexpr uint8_t kLastFlag = 1;
    const Bytes& payload = fragment.payload;
    if (payload.size() < 2 || payload.front() > kLastFlag ||
        incoming_.size() + payload.size() - 1 > kFrameHeaderBytes + kMaxFramePayload) {
        return false;
    }
    incoming_.insert(incoming_.end(), payload.begin() + 1, payload.end());
    if (payload.front() != kLastFlag) {
        return true;
    }
    // O quadro original, remontado: exatamente um, sem sobra e sem ser outro pedaço.
    FrameDecoder whole;
    whole.Feed(incoming_.data(), incoming_.size());
    incoming_.clear();
    Frame frame;
    if (whole.Next(frame) != FrameDecoder::Result::FrameReady || whole.BufferSize() != 0 ||
        frame.type == MsgType::Fragment) {
        return false;
    }
    on_frame_(frame);
    return true;
}

bool CoopConnection::Deliver(const Frame& received) {
    std::optional<Frame> opened;
    if (channel_) {
        opened = channel_->Open(received);
        if (!opened && received.type == MsgType::Reject && allow_plain_reject_ && !peer_proved_) {
            opened = received;
        } else if (!opened) {
            failed_to_prove_ = !peer_proved_;
            return false;
        } else {
            peer_proved_ = true;
        }
    }
    const Frame& frame = opened ? *opened : received;
    if (frame.type == MsgType::Fragment) {
        return AcceptFragment(frame);
    }
    on_frame_(frame);
    return true;
}

void CoopConnection::DropCorrupted() {
    // Fluxo corrompido: derruba sem entregar mais nada (ficha 16 §2).
    closing_ = true;
    socket_->abort();
    NotifyClosed();
}

qint64 CoopConnection::BytesToWrite() const {
    return (socket_ ? socket_->bytesToWrite() : 0) + waiting_bytes_;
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
    FeedSocket(/*all=*/true);        // o que esperava aqui também sai antes de fechar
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

void CoopConnection::SetReadSlice(int slice_ms) {
    read_slice_ms_ = slice_ms;
    if (socket_) {
        socket_->setReadBufferSize(slice_ms > 0 ? kSlicedReadBufferBytes : 0);
    }
}

void CoopConnection::OnReadyRead() {
    if (reading_) {
        return;   // a leitura em andamento já pega o que chegou
    }
    reading_ = true;
    const bool done = ReadSlice();
    reading_ = false;
    if (!done) {
        read_timer_.start(0);
    } else if (socket_closed_) {
        NotifyClosed();
    }
}

bool CoopConnection::ReadSlice() {
    QElapsedTimer slice;
    slice.start();
    while (!closing_ && socket_) {
        Frame frame;
        while (!closing_ && decoder_.Next(frame) == FrameDecoder::Result::FrameReady) {
            last_frame_.restart();
            last_activity_.restart();
            if (!Deliver(frame)) {
                DropCorrupted();
                return true;
            }
            if (read_slice_ms_ > 0 && slice.elapsed() >= read_slice_ms_) {
                return false;
            }
        }
        if (decoder_.HasError()) {
            DropCorrupted();
            return true;
        }
        if (closing_ || !socket_ || socket_->bytesAvailable() <= 0) {
            return true;
        }
        const QByteArray chunk = socket_->read(kReadChunkBytes);
        decoder_.Feed(reinterpret_cast<const uint8_t*>(chunk.constData()),
                      static_cast<size_t>(chunk.size()));
    }
    return true;
}

void CoopConnection::OnSocketClosed() {
    socket_closed_ = true;
    if (closing_ || (!reading_ && !read_timer_.isActive())) {
        NotifyClosed();
    }
    // Senão, a leitura em andamento trata o que falta e avisa no fim.
}

void CoopConnection::NotifyClosed() {
    if (closed_notified_) {
        return;
    }
    closed_notified_ = true;
    closing_ = true;
    waiting_.clear();
    waiting_bytes_ = 0;
    front_sent_ = 0;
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
