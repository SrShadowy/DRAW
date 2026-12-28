// Draw Coop — o convidado diante de um anfitrião que não se comporta. Um anfitrião falso (TCP em
// 127.0.0.1) fala o protocolo certo até entregar o documento e depois abusa:
//  - uma rajada de mensagens não prende a janela do convidado: ela respira entre as fatias;
//  - conferência de camada sem parar gasta só uma parcela pequena do tempo do convidado;
//  - documento anunciado acima do teto é recusado antes de chegar o primeiro byte.

#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "io/draw_io.hpp"
#include "net/coop_auth.hpp"
#include "net/coop_c4_messages.hpp"
#include "net/coop_client.hpp"
#include "net/coop_connection.hpp"
#include "net/coop_host.hpp"
#include "net/coop_tcp_transport.hpp"
#include "net/coop_tiles.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <algorithm>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <zlib.h>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 15000;
constexpr char kPassword[] = "tinta";
constexpr int kCanvasSize = 2048;
constexpr uint16_t kGuestId = 2;
constexpr int kCursorBurst = 200;
constexpr int kSlowSlotMs = 2;       // cada cursor custa isto ao convidado: 0,4 s na rajada
constexpr int kMinTicksInBurst = 10;
constexpr double kAbuseMs = 3000.0;  // trabalho que a rajada de conferências pede ao convidado
constexpr double kAllowedShare = 0.5;

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitMs) {
    QElapsedTimer t;
    t.start();
    while (!condition()) {
        if (t.elapsed() > timeout_ms) {
            return false;
        }
        DrawTest::PumpEventsFor(2);
    }
    return true;
}

// Conhece o protocolo e a senha, e manda o que o teste pedir.
class FakeHost {
public:
    FakeHost(const Canvas& canvas, uint64_t announced_bytes = 0) : announced_bytes_(announced_bytes) {
        const Status saved = DrawIO::SaveToBuffer(canvas, document_);
        assert(IsOk(saved));
        const bool listening = server_.listen(QHostAddress::LocalHost);
        assert(listening);
        QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this]() {
            conn_ = std::make_unique<CoopConnection>(
                new TcpTransport(server_.nextPendingConnection()), [this](const Frame& frame) { OnFrame(frame); }, []() {});
        });
    }

    [[nodiscard]] uint16_t Port() const { return server_.serverPort(); }
    void Send(MsgType type, const Bytes& payload) { conn_->Send(type, payload); }

private:
    void OnFrame(const Frame& frame) {
        if (frame.type == MsgType::Hello) {
            const auto hello = DecodeHello(frame.payload);
            const PakeExchange pake(PakeRole::Host, kPassword, hello->client_nonce);
            keys_ = pake.Finish(hello->share);
            conn_->Send(MsgType::Challenge, Encode(ChallengeMsg{pake.Share()}));
        } else if (frame.type == MsgType::Auth) {
            conn_->Secure(keys_->host_to_guest, keys_->guest_to_host);
        } else if (frame.type == MsgType::Join) {
            WelcomeMsg welcome;
            welcome.peer_id = kGuestId;
            welcome.peers = {PeerInfo{CoopHost::kHostPeerId, "falso", 0, PeerRole::Painter},
                             PeerInfo{kGuestId, "ana", 0, PeerRole::Painter}};
            conn_->Send(MsgType::Welcome, Encode(welcome));
            SendDocument();
        }
    }

    void SendDocument() {
        const auto crc = static_cast<uint32_t>(crc32(0L, document_.data(), static_cast<uInt>(document_.size())));
        const uint64_t total = announced_bytes_ > 0 ? announced_bytes_ : document_.size();
        conn_->Send(MsgType::SnapshotBegin, Encode(SnapshotBeginMsg{total, crc, 0}));
        for (size_t at = 0; at < document_.size(); at += kMaxFramePayload) {
            const auto first = document_.begin() + static_cast<std::ptrdiff_t>(at);
            const auto length = std::min<size_t>(kMaxFramePayload, document_.size() - at);
            conn_->Send(MsgType::SnapshotChunk, Bytes(first, first + static_cast<std::ptrdiff_t>(length)));
        }
        conn_->Send(MsgType::SnapshotEnd, {});
    }

    uint64_t announced_bytes_;
    Bytes document_;
    QTcpServer server_;
    std::unique_ptr<CoopConnection> conn_;
    std::optional<SessionKeys> keys_;
};

void PaintWholeSheet(Canvas& canvas) {
    Layer& layer = *canvas.ActiveLayer();
    for (int y = 0; y < kCanvasSize; y += Tile::SIZE) {
        for (int x = 0; x < kCanvasSize; x += Tile::SIZE) {
            layer.Grid().SetPixel(x, y, Color32(10, 20, 30, 255));   // um ponto por ladrilho basta
        }
    }
}

ClientConfig ConfigFor(const FakeHost& host) {
    ClientConfig config;
    config.host = QStringLiteral("127.0.0.1");
    config.port = host.Port();
    config.nick = "ana";
    config.password = kPassword;
    return config;
}

void TestBurstLetsTheWindowBreathe(const Canvas& canvas) {
    FakeHost host(canvas);
    CoopClient guest;
    bool joined = false;
    int cursors = 0;
    QObject::connect(&guest, &CoopClient::joined, &guest, [&joined]() { joined = true; });
    QObject::connect(&guest, &CoopSession::remoteCursor, &guest, [&cursors](const CursorMsg&) {
        ++cursors;
        QThread::msleep(kSlowSlotMs);
    });
    guest.Connect(ConfigFor(host));
    assert(WaitUntil([&joined]() { return joined; }));

    int ticks = 0;   // as voltas da janela com a rajada no meio
    QTimer window;
    QObject::connect(&window, &QTimer::timeout, &window, [&]() {
        ticks += (cursors > 0 && cursors < kCursorBurst) ? 1 : 0;
    });
    window.start(1);
    for (int i = 0; i < kCursorBurst; ++i) {
        host.Send(MsgType::Cursor, Encode(CursorMsg{CoopHost::kHostPeerId, double(i), 0.0, 0, -1, true}));
    }
    assert(WaitUntil([&cursors]() { return cursors == kCursorBurst; }));
    std::cout << "  rajada: " << cursors << " mensagens, a janela respirou " << ticks << " vezes" << std::endl;
    assert(ticks >= kMinTicksInBurst);
}

void TestChecksumFloodIsBounded(const Canvas& canvas) {
    FakeHost host(canvas);
    CoopClient guest;
    bool joined = false;
    int cursors = 0;
    QObject::connect(&guest, &CoopClient::joined, &guest, [&joined]() { joined = true; });
    QObject::connect(&guest, &CoopSession::remoteCursor, &guest, [&cursors](const CursorMsg&) { ++cursors; });
    guest.Connect(ConfigFor(host));
    assert(WaitUntil([&joined]() { return joined; }));

    const Layer& layer = *canvas.ActiveLayer();
    QElapsedTimer clock;
    clock.start();
    const uint32_t crc = ComputeLayerCrc32(layer);
    const double one_ms = std::max(0.01, static_cast<double>(clock.nsecsElapsed()) / 1e6);
    const int flood = static_cast<int>(kAbuseMs / one_ms) + 1;

    // A primeira conferência honesta tem de valer: a camada não bate e o convidado pede de novo.
    host.Send(MsgType::LayerChecksum, Encode(LayerChecksumMsg{layer.Id(), crc ^ 1u}));
    assert(WaitUntil([&guest]() { return guest.ChecksumResyncRequests() == 1; }));

    clock.restart();
    for (int i = 0; i < flood; ++i) {
        host.Send(MsgType::LayerChecksum, Encode(LayerChecksumMsg{layer.Id(), crc ^ 1u}));
    }
    host.Send(MsgType::Cursor, Encode(CursorMsg{CoopHost::kHostPeerId, 0.0, 0.0, 0, -1, true}));   // o fim da fila
    assert(WaitUntil([&cursors]() { return cursors == 1; }));
    const auto done = static_cast<double>(guest.ChecksumResyncRequests());
    std::cout << "  conferencias: " << flood << " pedidas (" << one_ms << " ms cada), " << done
              << " feitas, " << clock.elapsed() << " ms" << std::endl;
    assert(done < flood * kAllowedShare);
}

void TestHugeDocumentIsRefused(const Canvas& canvas) {
    FakeHost host(canvas, kMaxSnapshotBytes + 1);
    CoopClient guest;
    bool joined = false;
    bool ended = false;
    QObject::connect(&guest, &CoopClient::joined, &guest, [&joined]() { joined = true; });
    QObject::connect(&guest, &CoopSession::ended, &guest, [&ended](const QString&) { ended = true; });
    guest.Connect(ConfigFor(host));
    assert(WaitUntil([&ended]() { return ended; }));
    assert(!joined);
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Canvas canvas(kCanvasSize, kCanvasSize);
    PaintWholeSheet(canvas);
    TestHugeDocumentIsRefused(canvas);
    TestChecksumFloodIsBounded(canvas);
    TestBurstLetsTheWindowBreathe(canvas);
    std::cout << "[PASS] convidado diante de um anfitriao abusado" << std::endl;
    return 0;
}
