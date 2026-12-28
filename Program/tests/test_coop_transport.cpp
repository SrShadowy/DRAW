// A CoopConnection só conhece o CoopTransport: aqui ela roda sem socket nenhum, sobre um fio de
// memória que corta os bytes onde quer, como um repasse por WebSocket faz.

#undef NDEBUG
#include <cassert>

#include "event_wait.hpp"
#include "net/coop_connection.hpp"

#include <QCoreApplication>
#include <QPointer>
#include <algorithm>
#include <iostream>
#include <memory>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr size_t kBigPayload = 200 * 1024;
constexpr qint64 kOddPiece = 7;            // corta até o cabeçalho do quadro
constexpr qint64 kRelayPiece = 64 * 1024;  // o maior pedaço que o servidor de salas aceita
constexpr int kWaitMs = 10000;

class MemoryTransport final : public CoopTransport {
public:
    explicit MemoryTransport(qint64 piece) : piece_(piece) {}

    static void Join(MemoryTransport& a, MemoryTransport& b) {
        a.other_ = &b;
        b.other_ = &a;
    }

    void Open() override {}
    [[nodiscard]] bool IsOpen() const override { return open_; }
    void Write(const char* data, qint64 size) override {
        outgoing_.append(data, size);
        Schedule();
    }
    [[nodiscard]] qint64 BytesToWrite() const override { return outgoing_.size(); }
    [[nodiscard]] QByteArray Read(qint64 max_bytes) override {
        const QByteArray out = incoming_.left(max_bytes);
        incoming_.remove(0, out.size());
        return out;
    }
    [[nodiscard]] qint64 BytesAvailable() const override { return incoming_.size(); }
    void SetReadBufferBytes(qint64) override {}
    void Finish() override {
        finishing_ = true;
        Schedule();
    }
    void Abort() override { Shut(); }
    [[nodiscard]] QString PeerKey() const override { return QStringLiteral("memoria"); }

private:
    void Schedule() {
        if (!scheduled_) {
            scheduled_ = true;
            QMetaObject::invokeMethod(this, [this]() { Step(); }, Qt::QueuedConnection);
        }
    }
    void Step() {
        scheduled_ = false;
        if (!open_ || !other_) {
            return;
        }
        const QByteArray piece = outgoing_.left(piece_);
        outgoing_.remove(0, piece.size());
        if (!piece.isEmpty()) {
            other_->incoming_.append(piece);
            emit other_->ReadyRead();
            emit Written();
        }
        if (!outgoing_.isEmpty()) {
            Schedule();
        } else if (finishing_) {
            Shut();
        }
    }
    void Shut() {
        if (!open_) {
            return;
        }
        open_ = false;
        const QPointer<MemoryTransport> other = other_;
        emit Closed();
        if (other) {
            other->Shut();
        }
    }

    qint64 piece_;
    QByteArray outgoing_;
    QByteArray incoming_;
    QPointer<MemoryTransport> other_;
    bool open_ = true;
    bool finishing_ = false;
    bool scheduled_ = false;
};

Bytes Payload(size_t size) {
    constexpr uint32_t kFillMul = 2654435761U;
    constexpr int kFillShift = 24;
    Bytes bytes(size);
    for (size_t i = 0; i < size; ++i) {
        bytes[i] = static_cast<uint8_t>((static_cast<uint32_t>(i) * kFillMul) >> kFillShift);
    }
    return bytes;
}

void TestAnyPieceSize(qint64 piece, size_t payload_size) {
    std::cout << "[pedacos de " << piece << "] quadros chegam inteiros, em ordem, e o fim entrega tudo\n";
    auto* left = new MemoryTransport(piece);
    auto* right = new MemoryTransport(piece);
    MemoryTransport::Join(*left, *right);
    std::vector<Frame> received;
    bool closed = false;
    CoopConnection sender(left, [](const Frame&) {}, []() {});
    CoopConnection receiver(right, [&](const Frame& frame) { received.push_back(frame); }, [&]() { closed = true; });

    sender.Send(MsgType::Ping, Payload(8));
    sender.Send(MsgType::CommitTile, Payload(payload_size));
    sender.Send(MsgType::Reject, Payload(3));
    sender.Close();
    const bool ended = DrawTest::WaitFor([&]() { return closed; }, kWaitMs);
    assert(ended);
    assert(received.size() == 3);
    assert(received[0].type == MsgType::Ping && received[0].payload == Payload(8));
    assert(received[1].type == MsgType::CommitTile && received[1].payload == Payload(payload_size));
    assert(received[2].type == MsgType::Reject && received[2].payload == Payload(3));
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    TestAnyPieceSize(kOddPiece, 2000);
    TestAnyPieceSize(kRelayPiece, kBigPayload);
    std::cout << "OK\n";
    return 0;
}
