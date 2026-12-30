#include "coop_connection.hpp"

#include <QCoreApplication>
#include <algorithm>
#include <unordered_set>

namespace Draw::Coop {

namespace {
// Leitura em blocos: limita a memoria por chamada mesmo com o socket cheio.
constexpr qint64 kReadChunkBytes = 64 * 1024;
// Lendo em fatias, o que o Qt guarda à espera da próxima; o resto fica com quem mandou.
constexpr qint64 kSlicedReadBufferBytes = 256 * 1024;
// Quanto pode ficar na fila do socket antes de os quadros comuns esperarem aqui. Um quadro urgente
// espera no máximo isto, mais o que o sistema já aceitou e um quadro inteiro.
constexpr qint64 kSocketFeedBytes = 32 * 1024;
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

CoopConnection::CoopConnection(CoopTransport* transport, FrameHandler on_frame, ClosedHandler on_closed)
    : transport_(transport), on_frame_(std::move(on_frame)), on_closed_(std::move(on_closed)) {
    read_timer_.setSingleShot(true);
    QObject::connect(&read_timer_, &QTimer::timeout, &read_timer_, [this]() { OnReadyRead(); });
    since_connect_.start();
    last_frame_.start();
    last_activity_.start();
    QObject::connect(transport, &CoopTransport::ReadyRead, transport, [this]() { OnReadyRead(); });
    QObject::connect(transport, &CoopTransport::Closed, transport, [this]() { OnTransportClosed(); });
    QObject::connect(transport, &CoopTransport::Written, transport, [this]() {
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
    if (transport_) {
        transport_->disconnect();   // nenhum lambda com `this` sobrevive a este objeto
        transport_->Abort();
        if (g_destroying_at_exit || QCoreApplication::closingDown()) {
            delete transport_;
        } else {
            transport_->deleteLater();
        }
    }
}

void CoopConnection::Send(MsgType type, const Bytes& payload) {
    if (closing_ || !transport_ || !transport_->IsOpen()) {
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
    if (closing_ || !frame || !transport_ || !transport_->IsOpen()) {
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
        transport_->Write(reinterpret_cast<const char*>(sealed.data()), static_cast<qint64>(sealed.size()));
        return;
    }
    transport_->Write(reinterpret_cast<const char*>(frame.data()), static_cast<qint64>(frame.size()));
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
    while (transport_ && !waiting_.empty() && (all || transport_->BytesToWrite() < kSocketFeedBytes)) {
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
    transport_->Abort();
    NotifyClosed();
}

qint64 CoopConnection::BytesToWrite() const {
    return (transport_ ? transport_->BytesToWrite() : 0) + waiting_bytes_;
}

void CoopConnection::Close(int grace_ms) {
    if (closing_) {
        return;
    }
    closing_ = true;
    if (!transport_ || closed_notified_) {
        return;
    }
    // Prazo para a fila de saida esvaziar. Sem ele, um par que parou de ler deixaria o socket em
    // ClosingState para sempre (conexao meio-aberta ocupando vaga).
    grace_timer_ = new QTimer(transport_);
    grace_timer_->setSingleShot(true);
    QObject::connect(grace_timer_, &QTimer::timeout, transport_, [this]() { OnGraceExpired(); });
    grace_timer_->start(grace_ms);
    FeedSocket(/*all=*/true);        // o que esperava aqui também sai antes de fechar
    transport_->Finish();
}

void CoopConnection::Abort() {
    if (closed_notified_ || !transport_) {
        return;
    }
    closing_ = true;
    transport_->Abort();
    NotifyClosed();
}

void CoopConnection::OnGraceExpired() {
    if (closed_notified_ || !transport_) {
        return;
    }
    transport_->Abort();
    NotifyClosed();
}

void CoopConnection::SetReadSlice(int slice_ms) {
    read_slice_ms_ = slice_ms;
    if (transport_) {
        transport_->SetReadBufferBytes(slice_ms > 0 ? kSlicedReadBufferBytes : 0);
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
    } else if (transport_closed_) {
        NotifyClosed();
    }
}

bool CoopConnection::FinishLastFrame() {
    if (!finish_ || finish_()) {
        return true;
    }
    last_frame_.restart();   // quem está devendo é este lado: a outra ponta não está parada
    last_activity_.restart();
    return false;
}

bool CoopConnection::ReadSlice() {
    QElapsedTimer slice;
    slice.start();
    while (!closing_ && transport_) {
        Frame frame;
        while (!closing_) {
            if (!FinishLastFrame()) {
                return false;
            }
            if (decoder_.Next(frame) != FrameDecoder::Result::FrameReady) {
                break;
            }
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
        if (closing_ || !transport_ || transport_->BytesAvailable() <= 0) {
            return true;
        }
        const QByteArray chunk = transport_->Read(kReadChunkBytes);
        decoder_.Feed(reinterpret_cast<const uint8_t*>(chunk.constData()),
                      static_cast<size_t>(chunk.size()));
    }
    return true;
}

void CoopConnection::OnTransportClosed() {
    transport_closed_ = true;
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
    raw->finish_ = nullptr;
    if (raw->closed_notified_ || !raw->transport_) {
        raw->on_closed_ = nullptr;
        destroy_later();
        return;
    }
    raw->on_closed_ = destroy_later;
    if (raw->closing_) {
        // Ja estava fechando sem prazo proprio deste dono: garante um prazo.
        if (!raw->grace_timer_ && raw->transport_) {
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
