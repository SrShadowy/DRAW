// F14 — Ctrl+Z e Ctrl+Y do convidado antes de o anfitrião confirmar o gesto. Com atraso no fio, o
// desfazer logo depois de pintar pegava o traço ANTERIOR (ou era recusado e gastava o passo dele).

#include "brush/brush_engine.hpp"
#include "coop/slow_link.hpp"
#include "event_wait.hpp"
#include "core/canvas/canvas.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 12000;
constexpr char kPassword[] = "tinta";

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitMs) {
    QElapsedTimer t;
    t.start();
    while (!condition()) {
        if (t.elapsed() > timeout_ms) {
            return false;
        }
        DrawTest::PumpEventsFor(5);
    }
    return true;
}

uint64_t HashCanvas(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        h = (h ^ static_cast<uint64_t>(layer->Id())) * 1099511628211ULL;
        for (int32_t y = 0; y < canvas.Height(); y += 2) {
            for (int32_t x = 0; x < canvas.Width(); x += 2) {
                const Color32 c = layer->Grid().GetPixel(x, y);
                h = (h ^ ((uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a)) *
                    1099511628211ULL;
            }
        }
    }
    return h;
}

std::vector<StrokePoint> Stroke(double x0, double y0) {
    std::vector<StrokePoint> pts;
    for (int i = 0; i < 25; ++i) {
        pts.emplace_back(Vec2(x0 + 2.0 * i, y0 + 1.0 * i), 0.9, 0, 0, i * 8.0);
    }
    return pts;
}

void PaintViaSession(CoopSession& session, int32_t layer, double x0, double y0, Color32 color) {
    BrushParams pen;
    pen.size = 12.0;
    pen.stabilizer = StabilizerLevel::Off;
    BrushEngine engine;
    engine.SetParams(pen);
    engine.SetActiveColor(color);
    engine.SetStabilizerLevel(0);
    engine.SetTargetLayerId(layer);
    const std::vector<StrokePoint> pts = Stroke(x0, y0);
    engine.BeginStroke(*session.Document(), pts.front());
    const uint32_t ref = session.BeginLocalStroke(layer, pen, color, pts.front());
    for (size_t i = 1; i < pts.size(); ++i) {
        engine.UpdateStroke(*session.Document(), pts[i]);
        session.AddLocalPoint(ref, pts[i]);
    }
    engine.EndStroke(*session.Document());
    session.EndLocalStroke(ref, layer, engine.StrokeOldTiles());
}

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    int rejections = 0;
    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
        QObject::connect(client.get(), &CoopSession::editRejected,
                         [this](const QString&) { ++rejections; });
    }
    void Join(uint16_t port, const std::string& nick) {
        ClientConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = port;
        cfg.nick = nick;
        cfg.password = kPassword;
        client->Connect(cfg);
        assert(WaitUntil([this]() { return joined; }));
    }
};

constexpr int kDelayMs = 25;        // por sentido: a confirmação leva pelo menos o dobro
constexpr int kLinkKbit = 20000;
constexpr int kQuietMs = 6 * kDelayMs;

const Color32 kRed(200, 30, 30, 255);
const Color32 kBlue(30, 30, 200, 255);
const Color32 kGreen(20, 160, 60, 255);

// A Ana entra pelo fio lento; a Bia, direto.
struct Room {
    std::shared_ptr<Canvas> doc = std::make_shared<Canvas>(900, 700, 300.0);
    CoopHost host;
    std::unique_ptr<DrawTest::SlowLink> link;
    Guest ana;
    Guest bia;
    Room() {
        HostConfig cfg;
        cfg.room_name = "Sala";
        cfg.nick = "Anfitriao";
        cfg.password = kPassword;
        cfg.bind_address = QHostAddress::LocalHost;
        cfg.port = 0;
        cfg.mode = RoomMode::Free;
        cfg.document = doc;
        QString error;
        const bool started = host.Start(cfg, error);
        assert(started);
        link = std::make_unique<DrawTest::SlowLink>(host.ServerPort(), kLinkKbit, kDelayMs);
        ana.Join(link->Port(), "Ana");
        bia.Join(host.ServerPort(), "Bia");
    }
    ~Room() { host.Leave(); }
    CoopClient& Ana() { return *ana.client; }
    void Paint(CoopSession& who, double x, double y, Color32 color) {
        PaintViaSession(who, doc->GetLayer(0)->Id(), x, y, color);
    }
    // Tudo o que estava no fio chegou e nada mais espera.
    void Settle() {
        const bool sent = WaitUntil([&]() { return Ana().QueuedActions() == 0; });
        assert(sent);
        (void)WaitUntil([]() { return false; }, kQuietMs);
        // Com a máquina ocupada, a última mensagem ainda pode estar chegando: espera os três iguais.
        const bool same = WaitUntil([&]() {
            const uint64_t h = HashCanvas(*doc);
            return HashCanvas(*Ana().Document()) == h && HashCanvas(*bia.client->Document()) == h;
        });
        assert(same);
    }
    // Há tinta no começo do traço que começou em (x, y)?
    [[nodiscard]] bool Has(double x, double y) const {
        return doc->GetLayer(0)->Grid().GetPixel(static_cast<int>(x) + 2, static_cast<int>(y) + 1).a != 0;
    }
};

} // namespace

static void TestUndoTakesTheNewest() {
    std::cout << "[mira] Ctrl+Z logo depois de pintar tira o traço novo, longe ou no mesmo ladrilho..." << std::endl;
    const std::pair<double, double> places[] = {{600, 500}, {40, 100}};
    for (const auto& [x, y] : places) {
        Room room;
        room.Paint(room.Ana(), 40, 40, kRed);
        room.Settle();
        room.Paint(room.Ana(), x, y, kBlue);
        const bool first = room.Ana().RequestUndo();
        const SessionHistory shown = room.Ana().OwnHistory();
        assert(first && shown.done.size() == 1 && shown.undone.size() == 1);   // o painel já conta certo
        room.Settle();
        assert(room.Has(40, 40) && !room.Has(x, y) && room.ana.rejections == 0);
        const bool second = room.Ana().RequestUndo();   // e o passo do anterior não se perdeu
        room.Settle();
        assert(second && !room.Has(40, 40) && !room.Ana().RequestUndo());
    }
}

static void TestKeysInARow() {
    std::cout << "[seguidas] dois Ctrl+Z e dois Ctrl+Y sem esperar nada; Ctrl+Y anula o Ctrl+Z que nem saiu..."
              << std::endl;
    Room room;
    room.Paint(room.Ana(), 40, 40, kRed);
    room.Paint(room.Ana(), 40, 100, kBlue);
    room.Ana().RequestUndo();
    room.Ana().RequestUndo();
    room.Settle();
    assert(!room.Has(40, 40) && !room.Has(40, 100));
    room.Ana().RequestRedo();
    room.Ana().RequestRedo();
    room.Settle();
    assert(room.Has(40, 40) && room.Has(40, 100));

    room.Ana().RequestUndo();   // sai na hora; o Ctrl+Y espera a volta dele
    const bool redo = room.Ana().RequestRedo();
    room.Settle();
    assert(redo && room.Has(40, 100));

    room.Paint(room.Ana(), 600, 500, kGreen);
    room.Ana().RequestUndo();
    room.Ana().RequestRedo();
    assert(room.Ana().OwnHistory().done.size() == 3 && room.Ana().OwnHistory().undone.empty());
    room.Settle();
    assert(room.Has(600, 500) && room.ana.rejections == 0);
}

static void TestPaintAfterUndo() {
    std::cout << "[segue pintando] o Ctrl+Z vale para o traço da hora da tecla, não para o que veio depois..."
              << std::endl;
    Room room;
    room.Paint(room.Ana(), 40, 40, kRed);
    room.Ana().RequestUndo();
    room.Paint(room.Ana(), 600, 500, kBlue);
    room.Settle();
    assert(!room.Has(40, 40) && room.Has(600, 500));

    // No mesmo ladrilho o traço novo barra o desfazer. O passo volta para a fila: tirado o novo, sai.
    room.Paint(room.Ana(), 40, 40, kRed);
    room.Ana().RequestUndo();
    room.Paint(room.Ana(), 40, 100, kGreen);
    room.Settle();
    assert(room.ana.rejections == 1 && room.Has(40, 40) && room.Has(40, 100));
    room.Ana().RequestUndo();
    room.Settle();
    assert(room.Has(40, 40) && !room.Has(40, 100));
    room.Ana().RequestUndo();
    room.Settle();
    assert(!room.Has(40, 40) && room.ana.rejections == 1);
}

static void TestBlockedByAnotherPerson() {
    std::cout << "[outra pessoa] recusado por causa dela, o passo sai da fila e o Ctrl+Z segue para o anterior..."
              << std::endl;
    Room room;
    room.Paint(room.Ana(), 600, 500, kBlue);
    room.Paint(room.Ana(), 40, 40, kRed);
    room.Settle();
    room.Paint(*room.bia.client, 40, 100, kGreen);
    room.Settle();
    room.Ana().RequestUndo();
    room.Settle();
    assert(room.ana.rejections == 1 && room.Has(40, 40));
    room.Ana().RequestUndo();
    room.Settle();
    assert(!room.Has(600, 500) && room.ana.rejections == 1);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    TestUndoTakesTheNewest();
    TestKeysInARow();
    TestPaintAfterUndo();
    TestBlockedByAnotherPerson();
    std::cout << "CoopUndoPending: todos os testes passaram." << std::endl;
    return 0;
}
