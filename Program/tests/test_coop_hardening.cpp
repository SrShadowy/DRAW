// F14 — endurecimento da conexao do Draw Coop (backlog P0 do ROADMAP, 2026-12-01).
//  P0.1 presenca chega a quem ainda esta ENTRANDO (AwaitReady)
//  P0.2 REJECT/BYE chegam antes do socket ser destruido; conexao half-open e encerrada
//  P0.3 snapshot grande: sem falso timeout, sem travar a UI do Host, edicoes no meio chegam em ordem
// Usa um participante "cru" (socket falando o protocolo a mao) para parar no meio do caminho.

#include "brush/brush_engine.hpp"
#include "core/canvas.hpp"
#include "io/draw_io.hpp"
#include "net/coop_auth.hpp"
#include "net/coop_protocol.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTcpSocket>
#include <QTimer>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <functional>
#include <iostream>
#include <memory>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 20000;
constexpr char kPassword[] = "tinta";
constexpr int kSmallRawReadBuffer = 64 * 1024;

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitMs) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeout_ms) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    return true;
}

void Pump(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
}

void FlushDeferred() {
    Pump(50);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
}

uint64_t HashCanvas(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        h = (h ^ static_cast<uint64_t>(layer->Id())) * 1099511628211ULL;
        // Ordem DETERMINISTICA: a ordem do unordered_map difere entre documentos iguais.
        std::vector<uint64_t> keys;
        for (const auto& [key, tile] : layer->Grid().Tiles()) {
            keys.push_back(key);
        }
        std::sort(keys.begin(), keys.end());
        for (uint64_t key : keys) {
            const TilePtr& tile = layer->Grid().Tiles().at(key);
            h = (h ^ key) * 1099511628211ULL;
            const auto* bytes = reinterpret_cast<const uint8_t*>(tile->Data());
            for (size_t b = 0; b < Tile::BYTE_SIZE; b += 61) {   // amostra: hash rapido em doc grande
                h = (h ^ bytes[b]) * 1099511628211ULL;
            }
        }
    }
    return h;
}

// Documento com ruido (comprime mal): serializar e transferir leva tempo de verdade.
std::shared_ptr<Canvas> NoisyDocument(int32_t side) {
    auto doc = std::make_shared<Canvas>(side, side, 300.0);
    uint32_t state = 12345u;
    SparseGrid& grid = doc->ActiveLayer()->Grid();
    for (int32_t ty = 0; ty * Tile::SIZE < side; ++ty) {
        for (int32_t tx = 0; tx * Tile::SIZE < side; ++tx) {
            Color32* px = grid.GetOrCreateTile(tx, ty)->Data();
            for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
                state = state * 1664525u + 1013904223u;
                px[i] = Color32(static_cast<uint8_t>(state >> 24), static_cast<uint8_t>(state >> 16),
                                static_cast<uint8_t>(state >> 8), 255);
            }
        }
    }
    return doc;
}

std::shared_ptr<Canvas> SmallDocument() {
    auto doc = std::make_shared<Canvas>(400, 300, 300.0);
    for (int y = 20; y < 80; ++y) {
        for (int x = 20; x < 200; ++x) {
            doc->ActiveLayer()->Grid().SetPixel(x, y, Color32(40, 90, 210, 255));
        }
    }
    return doc;
}

// Participante "cru": fala o protocolo a mao e pode parar no meio (sem READY, sem ler...).
class RawPeer {
public:
    explicit RawPeer(bool small_read_buffer = false) {
        if (small_read_buffer) {
            socket_.setReadBufferSize(kSmallRawReadBuffer);   // nao ler = kernel enche = Host trava
        }
    }
    void Connect(uint16_t port) {
        socket_.connectToHost("127.0.0.1", port);
        assert(socket_.waitForConnected(kWaitMs));
    }
    void Send(MsgType type, const Bytes& payload = {}) {
        const Bytes frame = EncodeFrame(type, payload);
        socket_.write(reinterpret_cast<const char*>(frame.data()), static_cast<qint64>(frame.size()));
        socket_.flush();
    }
    void Read() {
        if (!reading_) {
            return;
        }
        const QByteArray chunk = socket_.readAll();
        decoder_.Feed(reinterpret_cast<const uint8_t*>(chunk.constData()), static_cast<size_t>(chunk.size()));
        Frame f;
        while (decoder_.Next(f) == FrameDecoder::Result::FrameReady) {
            frames_.push_back(f);
        }
    }
    bool WaitFor(MsgType type, int timeout_ms = kWaitMs) {
        return WaitUntil([&]() { Read(); return Find(type) != nullptr; }, timeout_ms);
    }
    const Frame* Find(MsgType type, size_t skip = 0) const {
        for (const Frame& f : frames_) {
            if (f.type == type && skip-- == 0) {
                return &f;
            }
        }
        return nullptr;
    }
    // Autentica e recebe WELCOME. Nao manda READY: fica em AwaitReady no Host.
    void HandshakeWithoutReady(uint16_t port, const std::string& nick) {
        Connect(port);
        const Nonce client_nonce = RandomNonce();
        Send(MsgType::Hello, Encode(HelloMsg{kCoopAppVersion, nick, client_nonce}));
        assert(WaitFor(MsgType::Challenge));
        const auto challenge = DecodeChallenge(Find(MsgType::Challenge)->payload);
        Send(MsgType::Auth, Encode(AuthMsg{ComputeAuthProof(kPassword, challenge->host_nonce, client_nonce)}));
        assert(WaitFor(MsgType::Welcome));
    }
    void StopReading() { reading_ = false; }
    bool Disconnected() const { return socket_.state() == QAbstractSocket::UnconnectedState; }
    QTcpSocket& Socket() { return socket_; }

private:
    QTcpSocket socket_;
    FrameDecoder decoder_;
    std::vector<Frame> frames_;
    bool reading_ = true;
};

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    bool ended = false;
    QString reason;
    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
        QObject::connect(client.get(), &CoopSession::ended, [this](const QString& r) {
            ended = true;
            reason = r;
        });
    }
    void Connect(uint16_t port, const std::string& nick, SessionTimeouts timeouts = {}) {
        ClientConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = port;
        cfg.nick = nick;
        cfg.password = kPassword;
        cfg.timeouts = timeouts;
        client->Connect(cfg);
    }
};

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

} // namespace

static void TestPresenceReachesJoiningPeer() {
    std::cout << "[P0.1] Quem ainda esta entrando recebe PEER_JOINED e PEER_LEFT..." << std::endl;
    auto host = StartHost(SmallDocument());
    RawPeer slow;
    slow.HandshakeWithoutReady(host->ServerPort(), "Lento");   // fica em AwaitReady
    Guest bia;
    bia.Connect(host->ServerPort(), "Bia");
    assert(WaitUntil([&]() { return bia.joined; }));
    const bool got_joined = slow.WaitFor(MsgType::PeerJoined, 2000);
    bia.client->Leave();
    const bool got_left = slow.WaitFor(MsgType::PeerLeft, 2000);
    std::cout << "  PEER_JOINED=" << got_joined << " PEER_LEFT=" << got_left << std::endl;
    assert(got_joined && DecodePeerInfo(slow.Find(MsgType::PeerJoined)->payload)->nick == "Bia");
    assert(got_left);
    host->Leave();
}

static void TestHostClosedSurvivesImmediateDestruction() {
    std::cout << "[P0.2a] Encerrar e destruir a sala na hora: o convidado recebe o motivo..." << std::endl;
    auto host = StartHost(SmallDocument());
    Guest ana;
    ana.Connect(host->ServerPort(), "Ana");
    assert(WaitUntil([&]() { return ana.joined; }));
    host->Leave();
    host.reset();   // como o controlador faz (deleteLater) sem o loop ter rodado
    assert(WaitUntil([&]() { return ana.ended; }));
    std::cout << "  Ana: \"" << ana.reason.toStdString() << "\"" << std::endl;
    assert(ana.reason == DescribeReject(RejectReason::HostClosed));
}

static void TestTimeoutRejectIsDelivered() {
    std::cout << "[P0.2b] Timeout de handshake: o REJECT chega antes de fechar..." << std::endl;
    SessionTimeouts fast;
    fast.handshake_ms = 200;
    fast.ping_interval_ms = 50;
    auto host = StartHost(SmallDocument(), fast);
    RawPeer mute;
    mute.Connect(host->ServerPort());
    mute.Send(MsgType::Hello, Encode(HelloMsg{kCoopAppVersion, "Mudo", RandomNonce()}));   // e nunca autentica
    assert(WaitUntil([&]() { mute.Read(); return mute.Disconnected(); }, 5000));
    mute.Read();
    const Frame* reject = mute.Find(MsgType::Reject);
    std::cout << "  REJECT recebido=" << (reject != nullptr) << std::endl;
    assert(reject && DecodeReject(reject->payload)->reason == RejectReason::Timeout);
    host->Leave();
}

static void TestPingDoesNotHoldHandshakeSlot() {
    std::cout << "[P0.2c] Sem senha, mandar PING nao segura a vaga para sempre..." << std::endl;
    SessionTimeouts fast;
    fast.handshake_ms = 300;
    fast.ping_interval_ms = 50;
    auto host = StartHost(SmallDocument(), fast);
    RawPeer squatter;
    squatter.Connect(host->ServerPort());
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 1500 && !squatter.Disconnected()) {
        squatter.Send(MsgType::Ping, Encode(PingMsg{1}));
        Pump(40);
    }
    std::cout << "  desconectado=" << squatter.Disconnected() << " em " << t.elapsed() << " ms" << std::endl;
    assert(squatter.Disconnected());
    host->Leave();
}

static void TestHalfOpenPeerIsReleased() {
    std::cout << "[P0.2d] Participante que para de ler: a sala encerra e LIBERA a conexao..." << std::endl;
    SessionTimeouts fast;
    fast.close_grace_ms = 100;
    // 16 MB de ruído: bem mais que os buffers do kernel no localhost (4 MB caberiam e o Host não travaria).
    auto host = StartHost(NoisyDocument(2048), fast);
    RawPeer stuck(/*small_read_buffer=*/true);
    stuck.HandshakeWithoutReady(host->ServerPort(), "Travado");
    stuck.StopReading();
    Pump(300);   // worker serializa (~185 ms); o Host enche o socket com o snapshot e trava na escrita
    host->Leave();
    const bool released = WaitUntil([&]() { return host->ConnectionCount() == 0; }, 3000);
    std::cout << "  conexoes restantes=" << host->ConnectionCount() << std::endl;
    assert(released);
}

static void TestBigSnapshotNoFalseTimeout() {
    std::cout << "[P0.3a] Documento grande: sem falso timeout enquanto transfere/carrega..." << std::endl;
    SessionTimeouts tight;
    tight.idle_ms = 150;
    tight.ping_interval_ms = 50;
    auto doc = NoisyDocument(2048);
    auto host = StartHost(doc, tight);
    Guest ana;
    ana.Connect(host->ServerPort(), "Ana", tight);
    const bool ok = WaitUntil([&]() { return ana.joined || ana.ended; }) && ana.joined;
    std::cout << "  entrou=" << ana.joined << " motivo='" << ana.reason.toStdString() << "'" << std::endl;
    assert(ok && HashCanvas(*ana.client->Document()) == HashCanvas(*doc));
    host->Leave();
}

static void TestHostUiNotBlockedBySnapshot() {
    std::cout << "[P0.3b] Serializar o snapshot nao trava a thread da UI do Host..." << std::endl;
    // 2048² de ruído: serializar leva ~185 ms; na thread da UI passaria do limite de 100 ms.
    auto doc = NoisyDocument(2048);
    const auto t0 = std::chrono::steady_clock::now();
    Bytes probe;
    assert(IsOk(DrawIO::SaveToBuffer(*doc, probe)));
    const auto serialize_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    auto host = StartHost(doc);
    RawPeer reader;   // le tudo rapido e descarta: o loop so mede o Host
    qint64 max_gap = 0;
    QElapsedTimer gap;
    gap.start();
    QTimer ticker;
    QObject::connect(&ticker, &QTimer::timeout, [&]() {
        max_gap = std::max(max_gap, gap.restart());
    });
    ticker.start(5);
    gap.restart();
    // Mede DESDE ANTES do AUTH: no codigo antigo a serializacao acontecia dentro do handshake.
    reader.HandshakeWithoutReady(host->ServerPort(), "Leitor");
    assert(reader.WaitFor(MsgType::SnapshotEnd));
    ticker.stop();
    std::cout << "  serializar=" << serialize_ms << " ms, maior pausa do loop=" << max_gap << " ms" << std::endl;
    assert(max_gap < std::max<qint64>(100, serialize_ms / 3));
    host->Leave();
}

static void TestEditsDuringSnapshotArriveInOrder() {
    std::cout << "[P0.3c] Edicoes do Host durante a entrada chegam depois do snapshot, em ordem..." << std::endl;
    auto doc = NoisyDocument(1536);
    auto host = StartHost(doc);
    Guest ana;
    ana.Connect(host->ServerPort(), "Ana");
    assert(WaitUntil([&]() { return host->ConnectionCount() == 1; }));
    Pump(20);
    // Pinta e cria camada enquanto a Ana ainda esta entrando.
    BrushEngine engine;
    BrushParams pen;
    pen.size = 20.0;
    pen.stabilizer = StabilizerLevel::Off;
    engine.SetParams(pen);
    engine.SetActiveColor(Color32(0, 0, 0, 255));
    engine.SetStabilizerLevel(0);
    const int base = doc->GetLayer(0)->Id();
    engine.SetTargetLayerId(base);
    const StrokePoint p0(Vec2(100, 100), 1.0);
    engine.BeginStroke(*doc, p0);
    const uint32_t ref = host->BeginLocalStroke(base, pen, Color32(0, 0, 0, 255), p0);
    for (int i = 1; i < 20; ++i) {
        engine.UpdateStroke(*doc, StrokePoint(Vec2(100 + 15 * i, 100 + 7 * i), 1.0, 0, 0, i * 16.0));
    }
    engine.EndStroke(*doc);
    host->EndLocalStroke(ref, base, engine.StrokeOldTiles());
    host->RequestAddLayer("Nova", base);
    const bool joined = WaitUntil([&]() { return ana.joined || ana.ended; }) && ana.joined;
    assert(joined);
    assert(WaitUntil([&]() { return ana.client->Document()->LayerCount() == doc->LayerCount() &&
                                    HashCanvas(*ana.client->Document()) == HashCanvas(*doc); }));
    host->Leave();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    // Uso: test_coop_hardening [nome]  — sem nome roda todos, em ordem.
    const std::vector<std::pair<std::string, void (*)()>> tests = {
        {"presenca", TestPresenceReachesJoiningPeer},
        {"encerrar", TestHostClosedSurvivesImmediateDestruction},
        {"timeout", TestTimeoutRejectIsDelivered},
        {"ping", TestPingDoesNotHoldHandshakeSlot},
        {"halfopen", TestHalfOpenPeerIsReleased},
        {"snapshot", TestBigSnapshotNoFalseTimeout},
        {"ui", TestHostUiNotBlockedBySnapshot},
        {"ordem", TestEditsDuringSnapshotArriveInOrder},
    };
    const std::string only = (argc > 1) ? argv[1] : std::string();
    for (const auto& [name, fn] : tests) {
        if (only.empty() || only == name) {
            fn();
            FlushDeferred();
        }
    }
    std::cout << "CoopHardening: todos os testes passaram." << std::endl;
    return 0;
}
