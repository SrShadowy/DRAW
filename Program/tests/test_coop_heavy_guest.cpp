// Traço pesado de um convidado: o anfitrião pinta em fatias e o laço de eventos roda entre elas. O
// resultado é o mesmo do traço pintado direto no motor, mesmo que a conexão caia no meio das fatias.

#include "brush/brush_default_presets.hpp"
#include "brush/brush_engine.hpp"
#include "canvas_pixel_hash.hpp"
#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTimer>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 20000;
constexpr int kPumpMs = 5;
constexpr int kReconnectBaseMs = 30;
constexpr int kReconnectMaxMs = 200;
constexpr int kShortWindowMs = 1;   // quem cai já perdeu o prazo na primeira conferência
constexpr double kHeavySize = 700.0;
constexpr int kHeavyPoints = 24;
constexpr size_t kMinSlices = 4;    // pintado de uma vez daria uma fatia por quadro (dois quadros)
constexpr char kPassword[] = "tinta";

const Color32 kRed(200, 30, 30, 255);
const Color32 kBlue(30, 30, 200, 255);

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitMs) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeout_ms) {
            return false;
        }
        DrawTest::PumpEventsFor(kPumpMs);
    }
    return true;
}

// Com estabilizador: o fim do traço ainda deve vários carimbos, e eles também saem em fatias.
BrushParams Heavy() {
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    for (const BrushPreset& preset : presets) {
        if (preset.id == "builtin_oil_pigment") {
            BrushParams p = preset.params;
            p.size = kHeavySize;
            p.stabilizer = StabilizerLevel::S3;
            return p;
        }
    }
    assert(false);
    return {};
}

BrushParams Light() {
    BrushParams p;
    p.size = 10.0;
    p.stabilizer = StabilizerLevel::Off;
    return p;
}

std::vector<StrokePoint> Points(double x0, double y0, double step, int count) {
    std::vector<StrokePoint> pts;
    for (int i = 0; i < count; ++i) {
        pts.emplace_back(Vec2(x0 + step * i, y0 + step * i / 2), 0.9, 0.0, 0.0, i * 8.0);
    }
    return pts;
}

std::vector<StrokePoint> HeavyPoints() { return Points(400, 400, 25, kHeavyPoints); }

std::shared_ptr<Canvas> MakeDocument() { return std::make_shared<Canvas>(1600, 1200, 300.0); }

// Pinta no documento; com `session`, manda os mesmos pontos, todos antes de o laço rodar.
void Paint(Canvas& doc, const BrushParams& pen, const std::vector<StrokePoint>& pts, Color32 color,
           CoopSession* session = nullptr) {
    const int layer = doc.GetLayer(0)->Id();
    BrushEngine engine;
    engine.SetParams(pen);
    engine.SetActiveColor(color);
    engine.SetStabilizerLevel(static_cast<int>(pen.stabilizer));
    engine.SetTargetLayerId(layer);
    engine.BeginStroke(doc, pts.front());
    const uint32_t ref = session ? session->BeginLocalStroke(layer, pen, color, pts.front()) : 0;
    for (size_t i = 1; i < pts.size(); ++i) {
        engine.UpdateStroke(doc, pts[i]);
        if (session) {
            session->AddLocalPoint(ref, pts[i]);
        }
    }
    engine.EndStroke(doc);
    if (session) {
        session->EndLocalStroke(ref, layer, engine.StrokeOldTiles());
    }
}

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    int reloads = 0;
    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
        QObject::connect(client.get(), &CoopSession::documentReloaded, [this]() { ++reloads; });
    }
    void Join(uint16_t port, const std::string& nick) {
        ClientConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = port;
        cfg.nick = nick;
        cfg.password = kPassword;
        cfg.timeouts.reconnect_base_ms = kReconnectBaseMs;
        cfg.timeouts.reconnect_max_ms = kReconnectMaxMs;
        client->Connect(cfg);
        const bool in = WaitUntil([this]() { return joined; });
        assert(in);
        DrawTest::PumpEventsFor(50);
    }
};

struct Room {
    std::shared_ptr<Canvas> doc = MakeDocument();
    CoopHost host;
    std::set<int> turns;   // voltas do laço de eventos em que o anfitrião pintou alguma coisa
    int turn = 0;
    std::function<void()> on_slice;
    QTimer ticker;

    explicit Room(int resume_window_ms = SessionTimeouts{}.resume_window_ms) {
        HostConfig cfg;
        cfg.room_name = "Sala";
        cfg.nick = "Anfitriao";
        cfg.password = kPassword;
        cfg.bind_address = QHostAddress::LocalHost;
        cfg.port = 0;
        cfg.mode = RoomMode::Free;
        cfg.document = doc;
        cfg.timeouts.resume_window_ms = resume_window_ms;
        QString error;
        const bool started = host.Start(cfg, error);
        assert(started);
        QObject::connect(&ticker, &QTimer::timeout, [this]() { ++turn; });
        ticker.start(0);
        QObject::connect(&host, &CoopSession::tilesChanged, [this]() {
            turns.insert(turn);
            if (on_slice) {
                on_slice();
            }
        });
    }
    ~Room() { host.Leave(); }
    [[nodiscard]] uint64_t Hash() const { return TestHash::HashCanvasPixels(*doc); }
    [[nodiscard]] bool SameAs(const Guest& guest) const {
        return TestHash::HashCanvasPixels(*guest.client->Document()) == Hash();
    }
};

uint64_t HeavyReference(bool with_host_stroke = false) {
    auto doc = MakeDocument();
    Paint(*doc, Heavy(), HeavyPoints(), kRed);
    if (with_host_stroke) {
        Paint(*doc, Light(), Points(1500, 100, 2, 10), kBlue);
    }
    return TestHash::HashCanvasPixels(*doc);
}

} // namespace

static void TestLoopRunsBetweenSlices() {
    std::cout << "[fatias] o laço roda no meio do traço pesado e o desenho sai igual..." << std::endl;
    Room room;
    Guest ana;
    ana.Join(room.host.ServerPort(), "Ana");
    Paint(*ana.client->Document(), Heavy(), HeavyPoints(), kRed, ana.client.get());
    const uint64_t expected = HeavyReference();
    const bool done = WaitUntil([&]() {
        return ana.client->PendingResendFrames() == 0 && room.Hash() == expected;
    });
    std::cout << "  " << room.turns.size() << " voltas do laço com pintura" << std::endl;
    assert(done && room.SameAs(ana));
    assert(room.turns.size() >= kMinSlices);
}

static void TestAnotherGuestIsServedMeanwhile() {
    std::cout << "[outra pessoa] o traço leve da Bia entra no meio do traço pesado da Ana..." << std::endl;
    Room room;
    Guest ana;
    Guest bia;
    ana.Join(room.host.ServerPort(), "Ana");
    bia.Join(room.host.ServerPort(), "Bia");
    bool bia_started = false;
    int before_bia = 0;   // pinturas do anfitrião sem a tinta da Bia na folha, e já com ela
    int after_bia = 0;
    room.on_slice = [&]() {
        const bool bia_painted = room.doc->GetLayer(0)->Grid().GetPixel(1502, 101).a != 0;
        ++(bia_painted ? after_bia : before_bia);
        if (!bia_started) {
            bia_started = true;   // o traço pesado já está pela metade
            Paint(*bia.client->Document(), Light(), Points(1500, 100, 2, 10), kBlue, bia.client.get());
        }
    };
    Paint(*ana.client->Document(), Heavy(), HeavyPoints(), kRed, ana.client.get());
    const bool seen = WaitUntil([&]() {
        return bia_started && ana.client->PendingResendFrames() == 0 && bia.client->PendingResendFrames() == 0;
    });
    const bool same = WaitUntil([&]() { return room.SameAs(ana) && room.SameAs(bia); });
    std::cout << "  " << before_bia << " pinturas antes da Bia, " << after_bia << " depois" << std::endl;
    assert(seen && same);
    assert(before_bia > 0 && after_bia >= static_cast<int>(kMinSlices));   // a Ana ainda estava sendo pintada
}

static void TestDropBetweenSlices() {
    std::cout << "[queda] caiu com o traço pela metade: na volta ele termina, sem ponto a mais nem a menos..."
              << std::endl;
    for (const bool whole_document : {false, true}) {
        Room room;
        Guest ana;
        ana.Join(room.host.ServerPort(), "Ana");
        const uint16_t ana_id = ana.client->LocalPeerId();
        bool dropped = false;
        room.on_slice = [&]() {
            if (!dropped && room.turns.size() == 2) {
                dropped = true;
                room.host.DebugDropPeer(ana_id);
            }
        };
        // Com a Ana fora, o anfitrião pinta e o histórico de reenvio dela se perde: volta com tudo.
        QObject::connect(&room.host, &CoopSession::remotePeerLink, [&](quint16, bool online) {
            if (!online && whole_document) {
                Paint(*room.doc, Light(), Points(1500, 100, 2, 10), kBlue, &room.host);
                room.host.DebugForgetResendHistory(ana_id);
            }
        });
        Paint(*ana.client->Document(), Heavy(), HeavyPoints(), kRed, ana.client.get());
        const uint64_t expected = HeavyReference(whole_document);
        const bool done = WaitUntil([&]() {
            return dropped && room.host.SuspendedCount() == 0 && !ana.client->IsReconnecting() &&
                   ana.client->PendingResendFrames() == 0 && room.Hash() == expected;
        });
        const bool same = WaitUntil([&]() { return room.SameAs(ana); });
        std::cout << "  recargas do documento na volta: " << ana.reloads << std::endl;
        assert(done && same && (ana.reloads > 0) == whole_document);
    }
}

static void TestExpiredGuestKeepsTheStroke() {
    std::cout << "[prazo vencido] quem não volta a tempo deixa na folha o que já tinha mandado..." << std::endl;
    Room room(kShortWindowMs);
    Guest ana;
    Guest bia;
    ana.Join(room.host.ServerPort(), "Ana");
    bia.Join(room.host.ServerPort(), "Bia");
    const uint16_t ana_id = ana.client->LocalPeerId();
    bool dropped = false;
    room.on_slice = [&]() {
        if (!dropped && room.turns.size() == 2) {
            dropped = true;
            room.host.DebugDropPeer(ana_id);
            QTimer::singleShot(0, ana.client.get(), [&]() { ana.client->Leave(); });
        }
    };
    Paint(*ana.client->Document(), Heavy(), HeavyPoints(), kRed, ana.client.get());
    const bool left = WaitUntil([&]() { return dropped && room.host.SuspendedCount() == 0 && room.host.ConnectionCount() == 1; });
    const bool same = WaitUntil([&]() { return room.SameAs(bia); });
    assert(left && same);
    assert(room.doc->GetLayer(0)->Grid().GetPixel(400, 400).a != 0);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    TestLoopRunsBetweenSlices();
    TestAnotherGuestIsServedMeanwhile();
    TestDropBetweenSlices();
    TestExpiredGuestKeepsTheStroke();
    std::cout << "CoopHeavyGuest: todos os testes passaram." << std::endl;
    return 0;
}
