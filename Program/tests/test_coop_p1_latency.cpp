// F14 — backlog P1 (latencia, banda e memoria em LAN/VPN). Teste que REPRODUZ antes da correcao:
//  nodelay  : socket sem TCP_NODELAY (Nagle + Delayed ACK atrasam Cursor/StrokePoints/Ping)
//  decoder  : FrameDecoder aloca um Bytes por cabecalho e nunca libera o buffer drenado
//  ping     : Ping com payload gigante ecoado de volta (ate 1 MiB por ping)
//  batch    : 1 quadro StrokePoints por ponto da mesa (centenas de syscalls por segundo)
//
// Uso: test_coop_p1_latency [nome] — sem nome roda todos.

#include "brush/brush_engine.hpp"
#include "event_wait.hpp"
#include "core/canvas/canvas.hpp"
#include "io/draw_io.hpp"
#include "coop_raw_crypto.hpp"
#include "net/coop_protocol.hpp"
#include "net/coop_client.hpp"
#include "net/coop_connection.hpp"
#include "net/coop_host.hpp"
#include "net/coop_tcp_transport.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <algorithm>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <utility>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 15000;
constexpr char kPassword[] = "tinta";
constexpr int kStrokePoints = 120;
constexpr size_t kOversizedPingBytes = 100 * 1024;   // < 1 MiB: quadro ACEITO, payload invalido

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitMs) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeout_ms) {
            return false;
        }
        DrawTest::PumpEventsFor(5);
    }
    return true;
}

void Pump(int ms) {
    WaitUntil([]() { return false; }, ms);
}

uint64_t HashCanvas(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        h = (h ^ static_cast<uint64_t>(layer->Id())) * 1099511628211ULL;
        for (int32_t y = 0; y < canvas.Height(); y += 3) {
            for (int32_t x = 0; x < canvas.Width(); x += 3) {
                const Color32 c = layer->Grid().GetPixel(x, y);
                h = (h ^ ((uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a)) *
                    1099511628211ULL;
            }
        }
    }
    return h;
}

std::shared_ptr<Canvas> SmallDocument() {
    auto doc = std::make_shared<Canvas>(600, 400, 300.0);
    for (int y = 20; y < 80; ++y) {
        for (int x = 20; x < 200; ++x) {
            doc->ActiveLayer()->Grid().SetPixel(x, y, Color32(40, 90, 210, 255));
        }
    }
    return doc;
}

std::unique_ptr<CoopHost> StartHost(std::shared_ptr<Canvas> doc, SessionTimeouts timeouts = {}) {
    auto host = std::make_unique<CoopHost>();
    HostConfig cfg;
    cfg.room_name = "Sala";
    cfg.nick = "Anfitriao";
    cfg.password = kPassword;
    cfg.bind_address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.mode = RoomMode::Free;
    cfg.document = std::move(doc);
    cfg.timeouts = timeouts;
    QString error;
    assert(host->Start(cfg, error));
    return host;
}

// Participante cru: fala o protocolo a mao, sem autenticar.
class RawPeer {
public:
    void Connect(uint16_t port) {
        socket_.connectToHost("127.0.0.1", port);
        assert(socket_.waitForConnected(kWaitMs));
    }
    void Authenticate(uint16_t port, const std::string& nick) {
        Connect(port);
        Send(MsgType::Hello, crypto_.Hello());
        assert(WaitFor(MsgType::Challenge));
        Send(MsgType::Auth, crypto_.Auth(*Find(MsgType::Challenge)));
        crypto_.Secure();
        Send(MsgType::Join, Encode(JoinMsg{nick}));
        assert(WaitFor(MsgType::SnapshotEnd));
        Send(MsgType::Ready);
    }
    void Send(MsgType type, const Bytes& payload = {}) {
        const Bytes frame = crypto_.Pack(EncodeFrame(type, payload));
        socket_.write(reinterpret_cast<const char*>(frame.data()), static_cast<qint64>(frame.size()));
        socket_.flush();
    }
    void Read() {
        const QByteArray chunk = socket_.readAll();
        decoder_.Feed(reinterpret_cast<const uint8_t*>(chunk.constData()),
                      static_cast<size_t>(chunk.size()));
        Frame f;
        while (decoder_.Next(f) == FrameDecoder::Result::FrameReady) {
            crypto_.Unpack(f);
            frames_.push_back(f);
        }
    }
    bool WaitFor(MsgType type, int timeout_ms = kWaitMs) {
        return WaitUntil([&]() { Read(); return Find(type) != nullptr; }, timeout_ms);
    }
    const Frame* Find(MsgType type) const {
        for (const Frame& f : frames_) {
            if (f.type == type) {
                return &f;
            }
        }
        return nullptr;
    }
    [[nodiscard]] size_t MaxPayload(MsgType type) const {
        size_t biggest = 0;
        for (const Frame& f : frames_) {
            if (f.type == type) {
                biggest = std::max(biggest, f.payload.size());
            }
        }
        return biggest;
    }
    bool Disconnected() const { return socket_.state() == QAbstractSocket::UnconnectedState; }

private:
    QTcpSocket socket_;
    DrawTest::RawCrypto crypto_{kPassword};
    FrameDecoder decoder_;
    std::vector<Frame> frames_;
};

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
    }
    void Connect(uint16_t port, const std::string& nick = "Ana", SessionTimeouts timeouts = {}) {
        ClientConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = port;
        cfg.nick = nick;
        cfg.password = kPassword;
        cfg.timeouts = timeouts;
        client->Connect(cfg);
        assert(WaitUntil([this]() { return joined; }));
    }
};

} // namespace

static void TestTcpNoDelay() {
    std::cout << "[nodelay] TCP_NODELAY no socket (LowDelayOption)... ";
    QTcpServer server;
    assert(server.listen(QHostAddress::LocalHost, 0));
    auto* socket = new QTcpSocket();
    CoopConnection conn(new TcpTransport(socket), [](const Frame&) {}, []() {});
    socket->connectToHost(QHostAddress::LocalHost, server.serverPort());
    assert(socket->waitForConnected(kWaitMs));
    assert(server.waitForNewConnection(kWaitMs));
    // Lado que CONECTA (o Cliente cria a conexao antes do connectToHost).
    const int client_option = socket->socketOption(QAbstractSocket::LowDelayOption).toInt();
    // Lado ACEITO (o Host recebe o socket ja conectado do QTcpServer).
    auto* accepted = server.nextPendingConnection();
    CoopConnection accepted_conn(new TcpTransport(accepted), [](const Frame&) {}, []() {});
    const int host_option = accepted->socketOption(QAbstractSocket::LowDelayOption).toInt();
    std::cout << "cliente=" << client_option << " host=" << host_option << std::endl;
    assert(client_option == 1 && host_option == 1);
}

static void TestFrameDecoderDrains() {
    std::cout << "[decoder] FrameDecoder libera o buffer depois de consumir tudo... ";
    Bytes stream;
    for (int i = 0; i < 200; ++i) {
        const Bytes frame = EncodeFrame(MsgType::Ping, Encode(PingMsg{static_cast<uint64_t>(i)}));
        stream.insert(stream.end(), frame.begin(), frame.end());
    }
    FrameDecoder decoder;
    decoder.Feed(stream.data(), stream.size());
    Frame frame;
    int count = 0;
    while (decoder.Next(frame) == FrameDecoder::Result::FrameReady) {
        assert(DecodePing(frame.payload)->token == static_cast<uint64_t>(count));
        ++count;
    }
    assert(count == 200 && !decoder.HasError());
    // Um quadro extra (parcial) nao pode fazer o buffer crescer para sempre.
    decoder.Feed(stream.data(), 5);
    (void)decoder.Next(frame);
    const size_t buffered = decoder.BufferSize();
    std::cout << "200 quadros, buffer restante=" << buffered << " bytes" << std::endl;
    assert(buffered <= kFrameHeaderBytes);
}

static void TestPingPayloadStrict() {
    std::cout << "[ping] Ping com payload gigante nao e ecoado de volta... ";
    auto host = StartHost(SmallDocument());
    RawPeer peer;
    peer.Authenticate(host->ServerPort(), "Pingador");
    peer.Send(MsgType::Ping, Bytes(kOversizedPingBytes, 0xAB));
    Pump(300);
    peer.Read();
    const size_t echoed = peer.MaxPayload(MsgType::Pong);
    // Um ping VALIDO continua respondendo com 8 bytes.
    peer.Send(MsgType::Ping, Encode(PingMsg{0x12345678ULL}));
    const bool ok = peer.WaitFor(MsgType::Pong, 3000);
    peer.Read();
    std::cout << "eco=" << echoed << " bytes, pong valido=" << ok << std::endl;
    assert(echoed == 0);
    assert(ok);
    // Nenhum Pong pode ter mais que os 8 bytes do token.
    assert(peer.MaxPayload(MsgType::Pong) == sizeof(uint64_t));
    host->Leave();
}

static void TestStrokePointsBatching() {
    std::cout << "[batch] Pontos do traco agrupados em poucos quadros, sem perder ordem nem pixels... ";
    auto doc = SmallDocument();
    auto host = StartHost(doc);
    Guest ana;
    ana.Connect(host->ServerPort());
    assert(WaitUntil([&]() { return HashCanvas(*ana.client->Document()) == HashCanvas(*doc); }));
    host->ResetStrokeCounters();

    const int32_t layer = doc->GetLayer(0)->Id();
    BrushParams pen;
    pen.size = 12.0;
    pen.stabilizer = StabilizerLevel::Off;
    BrushEngine engine;
    engine.SetParams(pen);
    engine.SetActiveColor(Color32(0, 0, 0, 255));
    engine.SetStabilizerLevel(0);
    engine.SetTargetLayerId(layer);
    const StrokePoint p0(Vec2(30, 30), 1.0);
    Canvas& local = *ana.client->Document();
    engine.BeginStroke(local, p0);
    const uint32_t ref = ana.client->BeginLocalStroke(layer, pen, Color32(0, 0, 0, 255), p0);
    for (int i = 1; i < kStrokePoints; ++i) {
        const StrokePoint pt(Vec2(30 + 3 * i, 30 + i), 1.0, 0, 0, i * 8.0);
        engine.UpdateStroke(local, pt);
        ana.client->AddLocalPoint(ref, pt);   // sem processEvents entre eles: mesma rajada
    }
    engine.EndStroke(local);
    ana.client->EndLocalStroke(ref, layer, engine.StrokeOldTiles());
    assert(WaitUntil([&]() { return HashCanvas(*doc) == HashCanvas(local); }));

    const auto [frames, points] = host->StrokeCounters();
    std::cout << kStrokePoints << " pontos em " << frames << " quadros (" << points << " pontos recebidos)"
              << std::endl;
    assert(points == static_cast<size_t>(kStrokePoints));
    // Com janela de 12 ms, uma rajada vira 1 quadro (ou 2 se o teto de pontos estourar).
    assert(frames <= 2);
    host->Leave();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    const std::vector<std::pair<std::string, void (*)()>> tests = {
        {"nodelay", TestTcpNoDelay},
        {"decoder", TestFrameDecoderDrains},
        {"ping", TestPingPayloadStrict},
        {"batch", TestStrokePointsBatching},
    };
    const std::string only = (argc > 1) ? argv[1] : std::string();
    for (const auto& [name, fn] : tests) {
        if (only.empty() || only == name) {
            fn();
            Pump(30);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
    }
    std::cout << "CoopP1: todos os testes passaram." << std::endl;
    return 0;
}
