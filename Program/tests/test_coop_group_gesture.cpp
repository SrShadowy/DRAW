// F39d — gesto em várias camadas numa sala do Draw Coop (mover/Ctrl+T em grupo). Cada camada vai como
// um delta, mas quem fez o gesto desfaz e refaz o gesto INTEIRO com um Ctrl+Z, no convidado e no
// anfitrião; dois gestos seguidos continuam dois passos.

#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <string>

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

// Pinta um quadrado no ladrilho (0, 0) da camada no documento da sessão e manda como delta.
void PaintDelta(CoopSession& session, int32_t layer_id, Color32 color, bool join_previous) {
    Layer* layer = session.Document()->FindLayerById(layer_id);
    assert(layer);
    const Tile* orig = layer->Grid().GetTile(0, 0);
    OldTiles old_tiles;
    old_tiles[SparseGrid::MakeKey(0, 0)] = orig ? std::make_shared<Tile>(*orig) : nullptr;
    for (int y = 20; y < 60; ++y) {
        for (int x = 20; x < 60; ++x) {
            layer->Grid().SetPixel(x, y, color);
        }
    }
    session.SubmitDelta(layer_id, {{0, 0}}, old_tiles, join_previous);
}

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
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

struct Room {
    std::shared_ptr<Canvas> doc = std::make_shared<Canvas>(300, 200, 300.0);
    CoopHost host;
    Guest ana;
    int32_t a = 0;
    int32_t b = 0;
    Room() {
        doc->AddLayer("B", LayerType::Raster);
        a = doc->GetLayer(0)->Id();
        b = doc->GetLayer(1)->Id();
        HostConfig cfg;
        cfg.room_name = "Sala";
        cfg.nick = "Anfitriao";
        cfg.password = kPassword;
        cfg.bind_address = QHostAddress::LocalHost;
        cfg.port = 0;
        cfg.mode = RoomMode::Free;
        cfg.document = doc;
        QString error;
        assert(host.Start(cfg, error));
        ana.Join(host.ServerPort(), "Ana");
    }
    bool Same() const { return HashCanvas(*ana.client->Document()) == HashCanvas(*doc); }
    bool Is(uint64_t h) const { return HashCanvas(*doc) == h && Same(); }
};

void TestGuestGesture() {
    std::cout << "[convidado] Gesto em duas camadas: um desfazer e um refazer para as duas\n";
    Room room;
    const uint64_t before = HashCanvas(*room.doc);
    PaintDelta(*room.ana.client, room.a, Color32(200, 30, 30, 255), false);
    PaintDelta(*room.ana.client, room.b, Color32(30, 30, 200, 255), true);
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) != before && room.Same(); }));
    const uint64_t moved = HashCanvas(*room.doc);
    assert(WaitUntil([&]() { return room.ana.client->CanUndoInSession(); }));

    room.ana.client->RequestUndo();
    assert(WaitUntil([&]() { return room.Is(before); }));
    assert(!room.ana.client->CanUndoInSession());   // as duas camadas saíram no mesmo passo

    assert(WaitUntil([&]() { return room.ana.client->CanRedoInSession(); }));
    room.ana.client->RequestRedo();
    assert(WaitUntil([&]() { return room.Is(moved); }));
    room.host.Leave();
}

void TestHostGesture() {
    std::cout << "[anfitriao] O mesmo no anfitriao\n";
    Room room;
    const uint64_t before = HashCanvas(*room.doc);
    PaintDelta(room.host, room.a, Color32(200, 30, 30, 255), false);
    PaintDelta(room.host, room.b, Color32(30, 30, 200, 255), true);
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) != before && room.Same(); }));
    const uint64_t moved = HashCanvas(*room.doc);

    room.host.RequestUndo();
    assert(WaitUntil([&]() { return room.Is(before); }));
    assert(!room.host.CanUndoInSession());
    room.host.RequestRedo();
    assert(WaitUntil([&]() { return room.Is(moved); }));
    assert(!room.host.CanRedoInSession());
    room.host.Leave();
}

void TestSeparateGestures() {
    std::cout << "[dois gestos] Dois gestos seguidos continuam dois passos de desfazer\n";
    Room room;
    PaintDelta(*room.ana.client, room.a, Color32(200, 30, 30, 255), false);
    assert(WaitUntil([&]() { return room.Same() && room.ana.client->CanUndoInSession(); }));
    const uint64_t first = HashCanvas(*room.doc);
    PaintDelta(*room.ana.client, room.b, Color32(30, 30, 200, 255), false);
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) != first && room.Same(); }));

    room.ana.client->RequestUndo();
    assert(WaitUntil([&]() { return room.Is(first); }));
    assert(room.ana.client->CanUndoInSession());   // o primeiro gesto continua desfazível
    room.host.Leave();
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    TestGuestGesture();
    TestHostGesture();
    TestSeparateGestures();
    std::cout << "CoopGroupGesture: todos os testes passaram." << std::endl;
    return 0;
}
