// F14 — endurecimento da conexao do Draw Coop (backlog P0 do ROADMAP, 2026-12-01).
//  P0.1 presenca chega a quem ainda esta ENTRANDO (AwaitReady)
//  P0.2 REJECT/BYE chegam antes do socket ser destruido; conexao half-open e encerrada
//  P0.3 snapshot grande: sem falso timeout, sem travar a UI do Host, edicoes no meio chegam em ordem
// Usa um participante "cru" (socket falando o protocolo a mao) para parar no meio do caminho.

#include "brush/brush_engine.hpp"
#include "event_wait.hpp"
#include "core/canvas/canvas.hpp"
#include "io/draw_io.hpp"
#include "coop_raw_crypto.hpp"
#include "net/coop_authority.hpp"
#include "net/coop_protocol.hpp"
#include "net/coop_c4_messages.hpp"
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
        DrawTest::PumpEventsFor(5);
    }
    return true;
}

void Pump(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        DrawTest::PumpEventsFor(5);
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
        const Bytes frame = crypto_.Pack(EncodeFrame(type, payload));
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
            crypto_.Unpack(f);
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
        Send(MsgType::Hello, crypto_.Hello());
        assert(WaitFor(MsgType::Challenge));
        Send(MsgType::Auth, crypto_.Auth(*Find(MsgType::Challenge)));
        crypto_.Secure();
        Send(MsgType::Join, Encode(JoinMsg{nick}));
        assert(WaitFor(MsgType::Welcome));
    }
    void StopReading() { reading_ = false; }
    bool Disconnected() const { return socket_.state() == QAbstractSocket::UnconnectedState; }
    QTcpSocket& Socket() { return socket_; }

private:
    QTcpSocket socket_;
    DrawTest::RawCrypto crypto_{kPassword};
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

std::unique_ptr<CoopHost> StartHost(std::shared_ptr<Canvas> doc, SessionTimeouts timeouts = {},
                                    size_t max_backlog_bytes = kMaxPeerBacklogBytes) {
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
    cfg.max_backlog_bytes = max_backlog_bytes;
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
    mute.Send(MsgType::Hello, DrawTest::RawCrypto(kPassword).Hello());   // e nunca autentica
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

static void TestResyncDedupAndOutOfSheet() {
    std::cout << "[P0.4] Resync: 4096 repetidos/fora da folha viram 1 ladrilho..." << std::endl;
    auto doc = SmallDocument();
    const int32_t layer_id = doc->ActiveLayer()->Id();
    auto host = StartHost(doc);
    RawPeer peer;
    peer.HandshakeWithoutReady(host->ServerPort(), "Repetidor");
    peer.Send(MsgType::Ready);
    ResyncRequestMsg req;
    req.layer_id = layer_id;
    for (size_t i = 0; i < kMaxDeltaTilesPerMsg - 2; ++i) {
        req.tiles.emplace_back(0, 0);
    }
    req.tiles.emplace_back(-1, 0);
    req.tiles.emplace_back(99, 99);
    peer.Send(MsgType::ResyncRequest, Encode(req));
    assert(peer.WaitFor(MsgType::Commit));
    const auto commit = DecodeCommit(peer.Find(MsgType::Commit)->payload);
    assert(commit && commit->tile_count == 1);
    host->Leave();
}

static DeltaSubmitMsg TestDelta(int32_t layer_id, uint32_t ref, size_t tiles, bool more) {
    DeltaSubmitMsg msg;
    msg.client_ref = ref;
    msg.layer_id = layer_id;
    msg.more = more;
    for (size_t i = 0; i < tiles; ++i) {
        DeltaTileEntry entry;
        entry.tx = static_cast<int32_t>(i);
        entry.ty = 0;
        entry.encoding = TileEncoding::Empty;
        msg.tiles.push_back(std::move(entry));
    }
    return msg;
}

static void TestDeltaTileBound() {
    std::cout << "[P0.5] Delta: primeira parte e soma acima da folha viram ProtocolError..." << std::endl;
    constexpr uint32_t kFirstRef = 1;
    {
        auto doc = SmallDocument();   // 400x300 = 2x2 ladrilhos
        const int32_t layer_id = doc->ActiveLayer()->Id();
        auto host = StartHost(doc);
        RawPeer peer;
        peer.HandshakeWithoutReady(host->ServerPort(), "DeltaLargo");
        peer.Send(MsgType::Ready);
        peer.Send(MsgType::DeltaSubmit, Encode(TestDelta(layer_id, kFirstRef, 5, true)));
        assert(peer.WaitFor(MsgType::Reject));
        const auto reject = DecodeReject(peer.Find(MsgType::Reject)->payload);
        assert(reject && reject->reason == RejectReason::ProtocolError);
        host->Leave();
    }
    {
        auto doc = SmallDocument();
        const int32_t layer_id = doc->ActiveLayer()->Id();
        auto host = StartHost(doc);
        RawPeer peer;
        peer.HandshakeWithoutReady(host->ServerPort(), "DeltaSomado");
        peer.Send(MsgType::Ready);
        peer.Send(MsgType::DeltaSubmit, Encode(TestDelta(layer_id, kFirstRef, 3, true)));
        peer.Send(MsgType::DeltaSubmit, Encode(TestDelta(layer_id, kFirstRef, 2, false)));
        assert(peer.WaitFor(MsgType::Reject));
        const auto reject = DecodeReject(peer.Find(MsgType::Reject)->payload);
        assert(reject && reject->reason == RejectReason::ProtocolError);
        host->Leave();
    }
}

// Conta as quedas que o anfitrião anuncia.
static void CountDrops(CoopHost& host, int& drops) {
    QObject::connect(&host, &CoopSession::remotePeerLink, [&drops](quint16, bool online) {
        drops += online ? 0 : 1;
    });
}

static void TestPeerThatNeverReadsIsCut() {
    std::cout << "[P0.6a] Quem pede sem parar e nao le e cortado..." << std::endl;
    constexpr int32_t kSide = 512;          // 2x2 ladrilhos de ruido: ~1,1 MB por pedido
    constexpr size_t kBacklog = 8u * 1024u * 1024u;
    constexpr int kRequests = 60;           // ~66 MB de resposta: passa do teto e do que o sistema guarda
    auto doc = NoisyDocument(kSide);
    const int32_t layer_id = doc->ActiveLayer()->Id();
    auto host = StartHost(doc, {}, kBacklog);
    int drops = 0;
    CountDrops(*host, drops);
    RawPeer peer(/*small_read_buffer=*/true);
    peer.HandshakeWithoutReady(host->ServerPort(), "Surdo");
    assert(peer.WaitFor(MsgType::SnapshotEnd));
    peer.Send(MsgType::Ready);
    peer.StopReading();
    ResyncRequestMsg req;
    req.layer_id = layer_id;
    req.tiles = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
    for (int i = 0; i < kRequests; ++i) {
        peer.Send(MsgType::ResyncRequest, Encode(req));
    }
    // Bem antes do corte por inatividade, que é outra proteção.
    assert(WaitUntil([&]() { return drops == 1; }, kIdleTimeoutMs / 3));
    host->Leave();
}

static void TestJoiningPeerQueueIsBounded() {
    std::cout << "[P0.6b] A fila de quem para no meio da entrada tambem tem teto..." << std::endl;
    constexpr int32_t kSide = 2048;         // ~18 MB: o envio para no meio, com a fila de edicoes aberta
    constexpr int kEdits = 10;              // ~18 MB cada; o teto e de duas folhas (32 MB)
    SessionTimeouts fast;
    fast.ping_interval_ms = 100;
    auto doc = NoisyDocument(kSide);
    auto host = StartHost(doc, fast, 0);
    RawPeer peer(/*small_read_buffer=*/true);
    peer.HandshakeWithoutReady(host->ServerPort(), "Parado");
    assert(peer.WaitFor(MsgType::SnapshotBegin));
    peer.StopReading();
    TileList tiles;
    for (int32_t i = 0; i < (kSide / Tile::SIZE) * (kSide / Tile::SIZE); ++i) {
        tiles.emplace_back(i % (kSide / Tile::SIZE), i / (kSide / Tile::SIZE));
    }
    for (int i = 0; i < kEdits && host->ConnectionCount() == 1; ++i) {
        host->SubmitDelta(doc->ActiveLayer()->Id(), tiles, {}, false);
        Pump(fast.ping_interval_ms * 2);
    }
    assert(WaitUntil([&]() { return host->ConnectionCount() == 0; }, fast.idle_ms / 3));
    host->Leave();
}

static void TestLaggingFriendComesBackEqual() {
    std::cout << "[P0.6c] Amigo que ficou para tras: cortado pelo teto, volta com tudo igual..." << std::endl;
    constexpr int32_t kSide = 1024;         // 4x4 ladrilhos: ~4,5 MB por camada, teto de 8 MB
    constexpr int kLayers = 4;
    SessionTimeouts quick;
    quick.ping_interval_ms = 100;
    auto doc = std::make_shared<Canvas>(kSide, kSide, 300.0);
    auto host = StartHost(doc, quick, 0);
    int drops = 0;
    CountDrops(*host, drops);
    Guest ana;
    ana.Connect(host->ServerPort(), "Ana", quick);
    assert(WaitUntil([&]() { return ana.joined && host->Peers().size() == 2; }));

    const auto noise = NoisyDocument(kSide);
    for (int i = 0; i < kLayers; ++i) {
        host->RequestAddLayer("Ruido", doc->GetLayer(doc->LayerCount() - 1)->Id());
        Layer& layer = *doc->GetLayer(doc->LayerCount() - 1);
        TileList tiles;
        OldTiles old_tiles;
        for (const auto& [key, tile] : noise->ActiveLayer()->Grid().Tiles()) {
            const int32_t tx = SparseGrid::KeyToTileX(key);
            const int32_t ty = SparseGrid::KeyToTileY(key);
            std::copy_n(tile->Data(), Tile::PIXEL_COUNT, layer.Grid().GetOrCreateTile(tx, ty)->Data());
            tiles.emplace_back(tx, ty);
            old_tiles[key] = nullptr;
        }
        host->SubmitDelta(layer.Id(), tiles, old_tiles, false);
    }
    // Tudo acumulou sem o laço de eventos rodar. O cursor dela faz o Host olhar a fila ainda cheia (o
    // batimento também olha, mas no Windows a fila pode esvaziar antes de ele vencer).
    ana.client->SendLocalCursor(CursorMsg{});
    assert(WaitUntil([&]() { return drops == 1; }));
    assert(WaitUntil([&]() { return ana.ended || (ana.client->Document()->LayerCount() == doc->LayerCount() &&
                                                  HashCanvas(*ana.client->Document()) == HashCanvas(*doc)); }));
    assert(!ana.ended && drops == 1);
    host->Leave();
}

static void SendHeavyBurst(bool says_bye) {
    std::cout << (says_bye ? "[P0.7b] Sair logo depois da rajada: o que foi mandado ainda e tratado..."
                           : "[P0.7a] Rajada de traco pesado: o anfitriao segue vivo e nada se perde...") << std::endl;
    constexpr int kFrames = 40;
    constexpr int kPointsPerFrame = 64;
    constexpr int32_t kSide = 2048;
    constexpr qint64 kMaxTimesLocal = 10;   // o anfitrião pinta o mesmo traço, em fatias
    auto doc = std::make_shared<Canvas>(kSide, kSide, 300.0);
    auto expected = std::make_shared<Canvas>(kSide, kSide, 300.0);   // os mesmos pontos, sem rede
    const int32_t layer_id = doc->ActiveLayer()->Id();
    auto host = StartHost(doc);
    RawPeer peer;
    peer.HandshakeWithoutReady(host->ServerPort(), "Metralha");
    assert(peer.WaitFor(MsgType::SnapshotEnd));
    peer.Send(MsgType::Ready);
    assert(WaitUntil([&]() { return host->Peers().size() == 2; }));
    qint64 max_gap = 0;
    QElapsedTimer gap;
    QTimer ticker;
    QObject::connect(&ticker, &QTimer::timeout, [&]() { max_gap = std::max(max_gap, gap.restart()); });
    BrushParams brush;
    brush.size = 600.0;
    brush.spacing = 0.02;
    brush.stabilizer = StabilizerLevel::Off;
    peer.Send(MsgType::StrokeBegin, Encode(StrokeBeginMsg{1, layer_id, brush, Color32(200, 20, 20, 255)}));
    CoopAuthority local(*expected, RoomMode::Free);
    assert(!local.BeginRemoteStroke(1, StrokeBeginMsg{1, expected->ActiveLayer()->Id(), brush, Color32(200, 20, 20, 255)}));
    QElapsedTimer local_time;
    local_time.start();
    int x = 0;
    for (int f = 0; f < kFrames; ++f) {
        StrokePointsMsg points{1, {}};
        for (int i = 0; i < kPointsPerFrame; ++i, ++x) {
            points.points.emplace_back(Vec2((x * 37) % kSide, (x * 13) % kSide), 1.0, 0, 0, x * 5.0);
        }
        peer.Send(MsgType::StrokePoints, Encode(points));
        (void)local.AddRemotePoints(1, points);
    }
    assert(local.EndRemoteStroke(1, 1));
    // Prazo pela máquina: no servidor do GitHub, dividindo o processador, o traço passa de 20 s.
    const int wait_ms = static_cast<int>(std::max<qint64>(kWaitMs, local_time.elapsed() * kMaxTimesLocal));
    StrokeEndMsg end;
    end.client_ref = 1;
    peer.Send(MsgType::StrokeEnd, Encode(end));
    if (says_bye) {
        peer.Send(MsgType::Bye);
        peer.Socket().disconnectFromHost();   // sai com quase tudo ainda por tratar
    }
    bool done = false;
    QObject::connect(host.get(), &CoopSession::remoteStrokeCommitted, [&](quint16, quint32) { done = true; });
    QElapsedTimer total;
    total.start();
    ticker.start(1);
    gap.start();
    assert(WaitUntil([&]() { return done; }, wait_ms));
    ticker.stop();
    max_gap = std::max(max_gap, gap.elapsed());   // o relógio pode nem ter batido
    std::cout << "  prazo=" << wait_ms << " ms, total=" << total.elapsed() << " ms, maior pausa do anfitriao=" << max_gap << " ms" << std::endl;
    assert(max_gap < total.elapsed() / 4);
    assert(HashCanvas(*doc) == HashCanvas(*expected));
    if (says_bye) {
        assert(WaitUntil([&]() { return host->ConnectionCount() == 0 && host->Peers().size() == 1; }, 3000));
    }
    host->Leave();
}

static void TestMessageBurstDoesNotFreezeHost() { SendHeavyBurst(false); }
static void TestLeavingMidBurstLosesNothing() { SendHeavyBurst(true); }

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
        {"resync", TestResyncDedupAndOutOfSheet},
        {"deltabound", TestDeltaTileBound},
        {"surdo", TestPeerThatNeverReadsIsCut},
        {"entrando", TestJoiningPeerQueueIsBounded},
        {"atrasado", TestLaggingFriendComesBackEqual},
        {"rajada", TestMessageBurstDoesNotFreezeHost},
        {"saida", TestLeavingMidBurstLosesNothing},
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
