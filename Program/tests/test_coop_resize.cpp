// F44d — redimensionar o canvas com a sala aberta, pela rede (loopback TCP). Critério: nos dois lados
// o canvas termina igual, com traço em andamento, convidado caído, entrando ou caindo no meio.

#include "brush/brush_engine.hpp"
#include "canvas_pixel_hash.hpp"
#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "io/draw_io.hpp"
#include "io/kra_reader.hpp"
#include "kra_fixture.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <cassert>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitTimeoutMs = 8000;
constexpr int kEventSliceMs = 5;
constexpr int kTestAckDelayMs = 20;
constexpr int kTestReconnectBaseMs = 30;
constexpr int kTestReconnectMaxMs = 200;
constexpr int kTestLayerChecksumMs = 200;
constexpr char kPassword[] = "tinta";

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitTimeoutMs) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeout_ms) {
            return false;
        }
        DrawTest::PumpEventsFor(kEventSliceMs);
    }
    return true;
}

void Pump(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        DrawTest::PumpEventsFor(kEventSliceMs);
    }
}

BrushParams Pen() {
    BrushParams p;
    p.size = 12.0;
    p.hardness = 0.8;
    p.spacing = 0.08;
    p.stabilizer = StabilizerLevel::Off;
    return p;
}

std::vector<StrokePoint> MakeStroke(double x0, double y0, double dx, double dy, int count = 30) {
    std::vector<StrokePoint> pts;
    for (int i = 0; i < count; ++i) {
        pts.emplace_back(Vec2(x0 + dx * i, y0 + dy * i), 0.8, 0.0, 0.0, i * 16.0);
    }
    return pts;
}

std::shared_ptr<Canvas> MakeDocument() {
    auto doc = std::make_shared<Canvas>(700, 500, 300.0);
    for (int y = 60; y < 200; ++y) {
        for (int x = 60; x < 400; ++x) {
            doc->ActiveLayer()->Grid().SetPixel(x, y, Color32(40, 90, 210, 255));
        }
    }
    return doc;
}

// Um traço local em andamento, como a UI faz: prévia no documento e os mesmos pontos para a sessão.
// Em passos, para cortar a conexão no meio.
class LiveStroke {
public:
    LiveStroke(CoopSession& session, int32_t layer_id, std::vector<StrokePoint> pts, Color32 color)
        : session_(session), layer_id_(layer_id), pts_(std::move(pts)) {
        engine_.SetParams(Pen());
        engine_.SetActiveColor(color);
        engine_.SetStabilizerLevel(0);
        engine_.SetTargetLayerId(layer_id);
        engine_.BeginStroke(*session_.Document(), pts_.front());
        ref_ = session_.BeginLocalStroke(layer_id, Pen(), color, pts_.front());
        session_.TrackLocalStroke(ref_, layer_id, &engine_.StrokeOldTiles());
    }
    void Advance(size_t upto) {
        for (; next_ < upto && next_ < pts_.size(); ++next_) {
            engine_.UpdateStroke(*session_.Document(), pts_[next_]);
            session_.AddLocalPoint(ref_, pts_[next_]);
        }
    }
    void Finish() {
        Advance(pts_.size());
        engine_.EndStroke(*session_.Document());
        session_.EndLocalStroke(ref_, layer_id_, engine_.StrokeOldTiles());
    }

private:
    CoopSession& session_;
    int32_t layer_id_;
    std::vector<StrokePoint> pts_;
    BrushEngine engine_;
    uint32_t ref_ = 0;
    size_t next_ = 1;
};

void PaintViaSession(CoopSession& session, int32_t layer_id, const std::vector<StrokePoint>& pts,
                     Color32 color) {
    LiveStroke stroke(session, layer_id, pts, color);
    stroke.Finish();
}

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    bool ended = false;
    QString end_reason;
    int reloads = 0;
    double shift_x = 0;   // soma do que o desenho andou na folha
    double shift_y = 0;
    bool rtt_measured = false;
    int rejections = 0;
    int peers_left = 0;
    std::vector<std::pair<int, bool>> links;   // (peer_id, online) na ordem em que chegaram
    int snapshot_percent = -1;
    std::function<void(int)> on_snapshot_progress;

    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
        QObject::connect(client.get(), &CoopClient::networkLatencyUpdated,
                         [this](int, int) { rtt_measured = true; });
        QObject::connect(client.get(), &CoopSession::ended, [this](const QString& reason) {
            ended = true;
            end_reason = reason;
        });
        QObject::connect(client.get(), &CoopSession::documentReloaded, [this]() { ++reloads; });
        QObject::connect(client.get(), &CoopSession::sheetShifted, [this](double dx, double dy) {
            shift_x += dx;
            shift_y += dy;
        });
        QObject::connect(client.get(), &CoopSession::editRejected, [this](const QString&) { ++rejections; });
        QObject::connect(client.get(), &CoopSession::remotePeerLeft, [this](quint16) { ++peers_left; });
        QObject::connect(client.get(), &CoopSession::remotePeerLink,
                         [this](quint16 id, bool online) { links.emplace_back(id, online); });
        QObject::connect(client.get(), &CoopSession::networkNotice,
                         [this](NetworkNoticeKind kind, const QString&, int percent) {
                             if (kind == NetworkNoticeKind::Progress && percent != snapshot_percent) {
                                 snapshot_percent = percent;
                                 if (on_snapshot_progress) {
                                     on_snapshot_progress(percent);
                                 }
                             }
                         });
    }
    static ClientConfig Config(uint16_t port, const std::string& nick) {
        ClientConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = port;
        cfg.nick = nick;
        cfg.password = kPassword;
        cfg.timeouts.ack_delay_ms = kTestAckDelayMs;
        cfg.timeouts.reconnect_base_ms = kTestReconnectBaseMs;
        cfg.timeouts.reconnect_max_ms = kTestReconnectMaxMs;
        return cfg;
    }
    void Join(const ClientConfig& cfg) {
        client->Connect(cfg);
        // Entrada concluída dos dois lados: o Pong do RTT inicial só chega depois de o Host
        // processar o Ready. Só `joined` deixa uma janela em que o Host ainda está na entrada, e um
        // corte ali recarrega o documento em vez de retomar.
        assert(WaitUntil([this]() { return joined && rtt_measured; }));
    }
    void Join(uint16_t port, const std::string& nick) { Join(Config(port, nick)); }
    [[nodiscard]] bool Online() const { return client->IsActive() && !client->IsReconnecting(); }
    // Conectado, com tudo que mandou já confirmado pelo Host.
    [[nodiscard]] bool Settled() const { return Online() && client->PendingResendFrames() == 0; }
};

HostConfig MakeHostConfig(const std::shared_ptr<Canvas>& doc, RoomMode mode = RoomMode::Free) {
    HostConfig cfg;
    cfg.room_name = "Sala";
    cfg.nick = "Anfitriao";
    cfg.password = kPassword;
    cfg.bind_address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.mode = mode;
    cfg.document = doc;
    cfg.timeouts.layer_checksum_ms = kTestLayerChecksumMs;
    cfg.timeouts.ack_delay_ms = kTestAckDelayMs;
    return cfg;
}

void StartHost(CoopHost& host, const HostConfig& cfg) {
    QString error;
    const bool started = host.Start(cfg, error);
    assert(started);
    (void)started;
}

const Color32 kRed(200, 20, 20, 255);

bool Same(const Canvas& a, const Canvas& b) {
    return a.Width() == b.Width() && a.Height() == b.Height() && a.LayerCount() == b.LayerCount() &&
           TestHash::HashCanvasPixels(a) == TestHash::HashCanvasPixels(b);
}

bool WaitSame(const Canvas& doc, Guest& guest) {
    return WaitUntil([&]() { return guest.Settled() && Same(doc, *guest.client->Document()); });
}

void TestGrowWhilePainting() {
    std::cout << "[1] crescer pelo centro, com um convidado no meio de um traço" << std::endl;
    auto doc = MakeDocument();
    CoopHost host;
    StartHost(host, MakeHostConfig(doc, RoomMode::PerLayer));
    Guest ana;
    Guest bia;
    ana.Join(host.ServerPort(), "Ana");
    bia.Join(host.ServerPort(), "Bia");
    ana.client->RequestAddLayer("Da Ana", -1);
    assert(WaitUntil([&]() { return doc->LayerCount() == 2 && ana.client->Document()->LayerCount() == 2 &&
                                    bia.client->Document()->LayerCount() == 2; }));
    const int32_t layer = doc->GetLayer(1)->Id();
    PaintViaSession(*ana.client, layer, MakeStroke(100, 300, 8, 1), kRed);
    assert(WaitUntil([&]() { return Same(*doc, *ana.client->Document()) && ana.client->CanUndoInSession(); }));

    LiveStroke open(*ana.client, layer, MakeStroke(300, 100, 6, 5), kRed);
    open.Advance(15);
    // Como a janela faz: o documento vai ser trocado, o traço termina antes.
    bool finished = false;
    QObject::connect(ana.client.get(), &CoopSession::documentAboutToReload, [&]() {
        if (!finished) {
            finished = true;
            open.Finish();
        }
    });
    assert(WaitUntil([&]() { return host.StrokeCounters().second > 30; }));   // chegou parte dele
    const Color32 corner = doc->GetLayer(0)->Grid().GetPixel(60, 60);
    const bool resized = host.ResizeDocument(1100, 900, CanvasAnchor::Center, 150.0);
    assert(resized);
    assert(doc->Width() == 1100 && doc->GetLayer(0)->Grid().GetPixel(260, 260) == corner);
    assert(host.Peers().size() == 3);   // ninguém some da sala enquanto recebe
    assert(WaitUntil([&]() { return ana.reloads == 1 && bia.reloads == 1; }));
    assert(WaitSame(*doc, ana) && WaitSame(*doc, bia));
    assert(ana.client->Document()->DPI() == 150.0);
    assert(ana.shift_x == 200 && ana.shift_y == 200 && bia.shift_x == 200);
    assert(!ana.client->CanUndoInSession() && !host.CanUndoInSession());
    assert(ana.links.empty() && ana.peers_left == 0 && bia.peers_left == 0);
    assert(ana.client->OwnerOf(layer) == ana.client->LocalPeerId() && ana.client->CanEditLayer(layer));

    // A sala segue: pintar na área nova e desfazer, dos dois lados.
    const uint64_t before = TestHash::HashCanvasPixels(*doc);
    PaintViaSession(*ana.client, layer, MakeStroke(800, 700, 8, 5), kRed);
    assert(WaitUntil([&]() { return TestHash::HashCanvasPixels(*doc) != before; }));
    assert(WaitSame(*doc, ana) && WaitSame(*doc, bia));
    assert(WaitUntil([&]() { return ana.client->CanUndoInSession(); }));
    ana.client->RequestUndo();
    assert(WaitUntil([&]() { return TestHash::HashCanvasPixels(*doc) == before; }));
    PaintViaSession(host, doc->GetLayer(0)->Id(), MakeStroke(850, 100, 5, 5), kRed);
    assert(WaitSame(*doc, ana) && WaitSame(*doc, bia));
    Pump(3 * kTestLayerChecksumMs);   // a conferência periódica não acha diferença
    assert(ana.client->ChecksumResyncRequests() == 0 && ana.client->DiffResyncRequests() == 0);
    assert(!ana.ended && !bia.ended);
}

void TestShrinkTwiceWhileJoining() {
    std::cout << "[2] encolher duas vezes seguidas, com alguém entrando" << std::endl;
    auto doc = MakeDocument();
    CoopHost host;
    StartHost(host, MakeHostConfig(doc));
    Guest ana;
    ana.Join(host.ServerPort(), "Ana");
    Guest bia;
    // Cada ponto da entrada: antes do documento, no meio e com ele já aberto (o Ready ainda a caminho).
    bool fired = false;
    bia.on_snapshot_progress = [&](int percent) {
        if (percent == 100 && !fired) {
            fired = true;
            const bool ok = host.ResizeDocument(600, 450, CanvasAnchor::Center, 300.0) &&
                            host.ResizeDocument(390, 300, CanvasAnchor::TopLeft, 300.0);
            assert(ok);
            (void)ok;
        }
    };
    bia.client->Connect(Guest::Config(host.ServerPort(), "Bia"));
    assert(WaitUntil([&]() { return fired && bia.joined; }));
    assert(WaitSame(*doc, ana) && WaitSame(*doc, bia));
    assert(bia.client->Document()->Width() == 390 && host.Peers().size() == 3);
    Guest caio;
    caio.client->Connect(Guest::Config(host.ServerPort(), "Caio"));
    assert(WaitUntil([&]() { return host.ConnectionCount() == 3; }));
    const bool again = host.ResizeDocument(800, 640, CanvasAnchor::TopLeft, 300.0);
    assert(again);
    assert(WaitUntil([&]() { return caio.joined; }));
    assert(WaitSame(*doc, ana) && WaitSame(*doc, bia) && WaitSame(*doc, caio));
    PaintViaSession(*caio.client, doc->GetLayer(0)->Id(), MakeStroke(500, 400, 8, 6), kRed);
    assert(WaitSame(*doc, ana) && WaitSame(*doc, bia) && WaitSame(*doc, caio));
    const bool refused = !host.ResizeDocument(0, 300, CanvasAnchor::TopLeft, 300.0);
    assert(refused && doc->Width() == 800);
    assert(!ana.ended && !bia.ended && !caio.ended);
}

void TestResizeWhileOffline() {
    std::cout << "[3] convidado fora do ar, com um traço na fila" << std::endl;
    auto doc = MakeDocument();
    CoopHost host;
    StartHost(host, MakeHostConfig(doc));
    Guest ana;
    ana.Join(host.ServerPort(), "Ana");
    const int32_t layer = doc->GetLayer(0)->Id();
    const uint16_t id = ana.client->LocalPeerId();
    host.DebugDropPeer(id);
    assert(WaitUntil([&]() { return ana.client->IsReconnecting(); }));
    PaintViaSession(*ana.client, layer, MakeStroke(100, 300, 8, 1), kRed);
    // Dois seguidos: ela só recebe a folha final e tem de saber a soma.
    const bool resized = host.ResizeDocument(800, 600, CanvasAnchor::Center, 300.0) &&
                         host.ResizeDocument(900, 700, CanvasAnchor::Center, 300.0);
    assert(resized);
    const uint64_t official = TestHash::HashCanvasPixels(*doc);
    assert(WaitSame(*doc, ana));
    assert(ana.shift_x == 100 && ana.shift_y == 100);
    // O traço da fila tinha as coordenadas antigas: sai, e ela é avisada.
    assert(TestHash::HashCanvasPixels(*doc) == official);
    assert(ana.rejections == 1 && ana.client->LocalPeerId() == id && !ana.ended);
    PaintViaSession(*ana.client, layer, MakeStroke(600, 500, 8, 3), kRed);
    assert(WaitUntil([&]() { return TestHash::HashCanvasPixels(*doc) != official; }));
    assert(WaitSame(*doc, ana));
}

void TestDropWhileReloading() {
    std::cout << "[4] cair enquanto recebe o canvas novo: volta, e quem não volta sai da sala" << std::endl;
    auto doc = MakeDocument();
    HostConfig config = MakeHostConfig(doc);
    config.timeouts.resume_window_ms = 1500;
    config.timeouts.ping_interval_ms = 100;   // o prazo de volta é conferido no batimento
#if defined(_WIN32)
    // No Wine o fechamento no meio do envio às vezes não é avisado, e quem tira a Bia da sala é o prazo
    // sem atividade (120 s de fábrica). Curto aqui, para o teste passar por ele.
    config.timeouts.snapshot_ms = 2000;
    config.timeouts.close_grace_ms = 500;
#endif
    CoopHost host;
    StartHost(host, config);
    Guest ana;
    Guest bia;
    ana.Join(host.ServerPort(), "Ana");
    bia.Join(host.ServerPort(), "Bia");
    bool cut = false;
    bia.on_snapshot_progress = [&](int) {
        if (!cut) {
            cut = true;
            QMetaObject::invokeMethod(bia.client.get(), [&]() { bia.client->DebugDropConnection(); },
                                      Qt::QueuedConnection);
        }
    };
    const bool resized = host.ResizeDocument(900, 700, CanvasAnchor::Center, 300.0);
    assert(resized);
    assert(WaitUntil([&]() { return cut; }));
    assert(WaitSame(*doc, ana) && WaitSame(*doc, bia));
    assert(host.Peers().size() == 3 && host.SuspendedCount() == 0);

    // De novo, e desta vez a Bia some de vez: os outros precisam saber que ela saiu.
    bia.on_snapshot_progress = nullptr;
    const bool again = host.ResizeDocument(640, 480, CanvasAnchor::TopLeft, 300.0);
    assert(again);
    bia.client.reset();
    assert(WaitUntil([&]() { return host.Peers().size() == 2 && ana.peers_left == 1; }));
    assert(WaitSame(*doc, ana) && !ana.ended);
}

// F46 — documento aberto de um .kra vira sala, recebe pintura e é salvo como .draw.
void TestHostKritaDocument() {
    std::cout << "[5] hospedar um documento do Krita, pintar e salvar" << std::endl;
    const std::filesystem::path dir = std::filesystem::temp_directory_path();
    const std::string kra = (dir / "draw_coop_krita.kra").string();
    const std::string saved = (dir / "draw_coop_krita.draw").string();
    KraFixture::WriteBytes(kra, KraFixture::Document(
        "<layer name=\"Cor\" nodetype=\"paintlayer\" filename=\"layer2\" channelflags=\"1110\"/>"
        "<layer name=\"Base\" nodetype=\"paintlayer\" filename=\"layer1\"/>",
        {{"proj/layers/layer1", KraFixture::LzfTile({10, 20, 30, 255})},
         {"proj/layers/layer1.defaultpixel", {200, 210, 220, 255}},
         {"proj/layers/layer2", KraFixture::RawTile({40, 50, 60, 128}, "64,64")}},
        "width=\"700\" height=\"500\""));
    auto doc = std::make_shared<Canvas>();
    const Status opened = KraReader::LoadFromFile(kra, *doc);
    assert(IsOk(opened) && doc->LayerCount() == 2);
    CoopHost host;
    StartHost(host, MakeHostConfig(doc));
    Guest ana;
    ana.Join(host.ServerPort(), "Ana");
    assert(WaitSame(*doc, ana));
    const uint64_t before = TestHash::HashCanvasPixels(*doc);
    PaintViaSession(*ana.client, doc->GetLayer(0)->Id(), MakeStroke(100, 300, 8, 1), kRed);
    assert(WaitUntil([&]() { return TestHash::HashCanvasPixels(*doc) != before; }));
    assert(WaitSame(*doc, ana));
    const Status stored = DrawIO::Save(saved, *doc);
    Canvas reopened;
    const Status loaded = DrawIO::Load(saved, reopened);
    assert(IsOk(stored) && IsOk(loaded) && Same(*doc, reopened));
    std::filesystem::remove(kra);
    std::filesystem::remove(saved);
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    TestGrowWhilePainting();
    TestShrinkTwiceWhileJoining();
    TestResizeWhileOffline();
    TestDropWhileReloading();
    TestHostKritaDocument();
    std::cout << "CoopResize: todos os testes passaram." << std::endl;
    return 0;
}
