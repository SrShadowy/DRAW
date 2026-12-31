// F14/C4 — refazer cooperativo. Reproduz o problema: depois do UNDO_REQUEST nao havia como
// devolver o conteudo, e CanvasWidget::Redo() ficava bloqueado com CoopBlocksEdit("Refazer").

#include "brush/brush_engine.hpp"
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

struct Room {
    std::shared_ptr<Canvas> doc = std::make_shared<Canvas>(500, 400, 300.0);
    CoopHost host;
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
        assert(host.Start(cfg, error));
        ana.Join(host.ServerPort(), "Ana");
        bia.Join(host.ServerPort(), "Bia");
    }
    int32_t Layer() const { return doc->GetLayer(0)->Id(); }
    bool Same() const {
        const uint64_t h = HashCanvas(*doc);
        return HashCanvas(*ana.client->Document()) == h &&
               HashCanvas(*bia.client->Document()) == h;
    }
};

} // namespace

static void TestBasicRedo() {
    std::cout << "[basico] Pintar -> desfazer -> refazer devolve o mesmo documento... " << std::endl;
    Room room;
    const uint64_t before = HashCanvas(*room.doc);
    PaintViaSession(*room.ana.client, room.Layer(), 40, 40, Color32(200, 30, 30, 255));
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) != before && room.Same(); }));
    const uint64_t painted = HashCanvas(*room.doc);
    assert(room.ana.client->CanUndoInSession());
    room.ana.client->RequestUndo();
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) == before && room.Same(); }));
    std::cout << "  desfazer ok; pode refazer=" << room.ana.client->CanRedoInSession() << std::endl;
    assert(room.ana.client->CanRedoInSession());
    room.ana.client->RequestRedo();
    const bool ok = WaitUntil([&]() { return HashCanvas(*room.doc) == painted && room.Same(); });
    std::cout << "  refazer devolveu o estado pintado: " << ok << std::endl;
    assert(ok);
    room.host.Leave();
}

static void TestRedoChain() {
    std::cout << "[cadeia] 3 commits, 3 desfazer, 3 refazer, na ordem... " << std::endl;
    Room room;
    std::vector<uint64_t> states{HashCanvas(*room.doc)};
    for (int i = 0; i < 3; ++i) {
        PaintViaSession(*room.ana.client, room.Layer(), 40, 40 + 14 * i,
                        Color32(0, 40 * i, 90, 255));
        assert(WaitUntil([&]() { return HashCanvas(*room.doc) != states.back() && room.Same(); }));
        states.push_back(HashCanvas(*room.doc));
    }
    for (int i = 2; i >= 0; --i) {
        room.ana.client->RequestUndo();
        assert(WaitUntil([&]() { return HashCanvas(*room.doc) == states[static_cast<size_t>(i)] &&
                                       room.Same(); }, 3000));
    }
    for (int i = 1; i <= 3; ++i) {
        assert(room.ana.client->CanRedoInSession());
        room.ana.client->RequestRedo();
        assert(WaitUntil([&]() { return HashCanvas(*room.doc) == states[static_cast<size_t>(i)] &&
                                       room.Same(); }, 3000));
    }
    std::cout << "  3 redos na ordem, documentos identicos nos tres" << std::endl;
    // Refeitos, os traços saem de novo um a um, inclusive os de baixo.
    for (int i = 2; i >= 0; --i) {
        room.ana.client->RequestUndo();
        assert(WaitUntil([&]() { return HashCanvas(*room.doc) == states[static_cast<size_t>(i)] &&
                                       room.Same(); }, 3000));
    }
    assert(room.ana.rejections == 0);
    std::cout << "  e 3 desfazeres depois deles" << std::endl;
    room.host.Leave();
}

// O traço da Bia, desfeito e refeito, está por cima do da Ana: o Ctrl+Z da Ana não pode apagá-lo.
static void TestRedoneStrokeProtectsTheOneAbove() {
    std::cout << "[por cima] Desfazer por baixo de um traço refeito é recusado... " << std::endl;
    Room room;
    const uint64_t before = HashCanvas(*room.doc);
    PaintViaSession(*room.ana.client, room.Layer(), 40, 40, Color32(200, 30, 30, 255));
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) != before && room.Same(); }));
    const uint64_t under = HashCanvas(*room.doc);
    PaintViaSession(*room.bia.client, room.Layer(), 40, 54, Color32(20, 160, 60, 255));
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) != under && room.Same(); }));
    const uint64_t both = HashCanvas(*room.doc);
    room.bia.client->RequestUndo();
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) == under && room.Same(); }));
    room.bia.client->RequestRedo();
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) == both && room.Same(); }));
    room.ana.client->RequestUndo();
    assert(WaitUntil([&]() { return room.ana.rejections == 1; }));
    assert(HashCanvas(*room.doc) == both && room.Same());
    room.host.Leave();
}

static void TestRedoInvalidatedByNewCommit() {
    std::cout << "[invalida] Pintar depois de desfazer invalida o redo... " << std::endl;
    Room room;
    const uint64_t before = HashCanvas(*room.doc);
    PaintViaSession(*room.ana.client, room.Layer(), 40, 40, Color32(200, 30, 30, 255));
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) != before && room.Same(); }));
    room.ana.client->RequestUndo();
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) == before && room.Same(); }));
    assert(room.ana.client->CanRedoInSession());
    // Pintura nova NO MESMO TILE: o redo do estado antigo nao pode mais ser aplicado.
    PaintViaSession(*room.bia.client, room.Layer(), 40, 40, Color32(20, 160, 60, 255));
    assert(WaitUntil([&]() { return HashCanvas(*room.doc) != before && room.Same(); }));
    const uint64_t after_new = HashCanvas(*room.doc);
    const int rej_before = room.ana.rejections;
    room.ana.client->RequestRedo();
    // A recusa chega (REJECTED); se nao chegar, espera um pouco e exige que nada tenha mudado.
    (void)WaitUntil([&]() { return room.ana.rejections > rej_before; }, 2000);
    QElapsedTimer settle;
    settle.start();
    while (settle.elapsed() < 200) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    assert(HashCanvas(*room.doc) == after_new && room.Same());
    std::cout << "  redo recusado, documento permanece o da pintura nova" << std::endl;
    room.host.Leave();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    const std::string only = (argc > 1) ? argv[1] : "";
    if (only.empty() || only == "basico") TestBasicRedo();
    if (only.empty() || only == "cadeia") TestRedoChain();
    if (only.empty() || only == "invalida") TestRedoInvalidatedByNewCommit();
    if (only.empty() || only == "por_cima") TestRedoneStrokeProtectsTheOneAbove();
    std::cout << "CoopRedo: todos os testes passaram." << std::endl;
    return 0;
}
