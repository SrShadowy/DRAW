// Draw Coop — traço de Linework feito para derrubar a sala. Quem manda tem a senha e a própria
// camada, e o Host tem de seguir de pé e responder logo:
//  - nós nos cantos do limite de coordenada (92 bytes que viravam bilhões de ladrilhos);
//  - milhares de nós distantes (147 KB que viravam gigabytes de amostras já na leitura);
//  - o traço que ficou na camada não pode estourar depois, ao ser editado, apagado ou desfeito;
//  - rabisco grosso cobrindo a folha inteira;
//  - camada grande demais para caber no quadro que o Host difunde: recusada, ninguém cai.

#include "canvas_pixel_hash.hpp"
#include "core/canvas/canvas.hpp"
#include "core/history/document_transaction.hpp"
#include "core/history/history_manager.hpp"
#include "event_wait.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"
#include "net/coop_linework_messages.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QString>
#include <QTcpServer>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 20000;
// Folgado para Debug e Wine; antes da correção cada ataque levava de vários segundos a nunca voltar.
constexpr int kAttackMs = 4000;
constexpr int kCanvasW = 1920;
constexpr int kCanvasH = 1080;
constexpr char kPassword[] = "traco";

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

ControlNode Node(double x, double y, float weight = 2) {
    ControlNode n;
    n.position = Vec2(x, y);
    n.weight = weight;
    n.color = Color32(20, 40, 200);
    return n;
}

LineworkStroke Stroke(std::vector<ControlNode> nodes, LineworkInterpolation how) {
    LineworkStroke s;
    s.nodes = std::move(nodes);
    s.interpolation = how;
    return s;
}

// Nós alternando entre os dois cantos do limite de coordenada.
LineworkStroke FarZigzag(size_t nodes, LineworkInterpolation how) {
    std::vector<ControlNode> out;
    for (size_t i = 0; i < nodes; ++i) {
        const double at = (i % 2 == 0) ? -kLineworkMaxAbsCoordinatePx : kLineworkMaxAbsCoordinatePx;
        out.push_back(Node(at, at));
    }
    return Stroke(std::move(out), how);
}

// Rabisco que cruza a folha de lado a lado, com a espessura dada.
LineworkStroke PageScribble(size_t nodes, float weight, double y_span) {
    std::vector<ControlNode> out;
    for (size_t i = 0; i < nodes; ++i) {
        out.push_back(Node((i % 2 == 0) ? 0 : kCanvasW, y_span * static_cast<double>(i) / static_cast<double>(nodes),
                           weight));
    }
    return Stroke(std::move(out), LineworkInterpolation::Linear);
}

struct Room {
    std::shared_ptr<Canvas> doc = std::make_shared<Canvas>(kCanvasW, kCanvasH);
    CoopHost host;
    CoopClient mallory;
    CoopClient ana;
    int drops = 0;
    int rejections = 0;
    int layer = -1;

    void Open() {
        QTcpServer probe;
        const bool probed = probe.listen(QHostAddress::Any, 0);
        assert(probed);
        (void)probed;
        HostConfig config;
        config.port = probe.serverPort();
        config.nick = "Dono";
        config.password = kPassword;
        config.document = doc;
        probe.close();
        QString error;
        const bool started = host.Start(config, error);
        assert(started);
        (void)started;
        QObject::connect(&host, &CoopSession::remotePeerLink, [this](quint16, bool online) { drops += online ? 0 : 1; });
        QObject::connect(&host, &CoopSession::remotePeerLeft, [this](quint16) { ++drops; });
        Join(mallory, "Mallory", config.port);
        Join(ana, "Ana", config.port);
        QObject::connect(&mallory, &CoopSession::editRejected, [this](const QString&) { ++rejections; });

        mallory.RequestAddLayer("Linhas", doc->GetLayer(0)->Id(), LayerType::VectorLinework);
        assert(WaitUntil([this]() { return doc->LayerCount() == 2 && ana.Document()->LayerCount() == 2; }));
        for (size_t i = 0; i < doc->LayerCount(); ++i) {
            if (doc->GetLayer(i)->IsLinework()) {
                layer = doc->GetLayer(i)->Id();
            }
        }
        assert(layer >= 0);
    }

    void Join(CoopClient& client, const char* nick, uint16_t port) {
        bool joined = false;
        const auto link = QObject::connect(&client, &CoopClient::joined, [&joined]() { joined = true; });
        QObject::connect(&client, &CoopSession::ended, [this](const QString&) { ++drops; });
        ClientConfig config;
        config.host = "127.0.0.1";
        config.port = port;
        config.nick = nick;
        config.password = kPassword;
        client.Connect(config);
        assert(WaitUntil([&joined]() { return joined; }));
        QObject::disconnect(link);
    }

    const LineworkModel& Lines() const { return *doc->FindLayerById(layer)->Linework(); }

    // Manda como veio, sem passar pelo modelo local (é o que um cliente adulterado faz).
    void Attack(const char* name, LineworkOpKind kind, uint32_t id, const LineworkStroke& stroke) {
        QElapsedTimer t;
        t.start();
        mallory.PublishLocalLineworkEdits(layer, {{kind, id, stroke, {}}});
        assert(WaitUntil([this]() { return mallory.PendingResendFrames() == 0; }));
        std::cout << "    " << name << ": " << t.elapsed() << " ms" << std::endl;
        assert(t.elapsed() < kAttackMs);
        assert(drops == 0);
        assert(host.IsActive() && mallory.IsActive() && ana.IsActive());
    }
};

// Um traço comum depois do ataque chega igual a todo mundo.
void AssertRoomStillWorks(Room& room) {
    const size_t before = room.Lines().Strokes().size();
    const LineworkStroke plain = Stroke({Node(100, 100, 8), Node(400, 300, 8)}, LineworkInterpolation::Smooth);
    room.Attack("traço comum", LineworkOpKind::Add, 1, plain);
    assert(room.Lines().Strokes().size() == before + 1);
    assert(WaitUntil([&room]() {
        return TestHash::HashCanvasPixels(*room.doc) == TestHash::HashCanvasPixels(*room.ana.Document()) &&
               TestHash::HashCanvasPixels(*room.doc) == TestHash::HashCanvasPixels(*room.mallory.Document());
    }));
    assert(room.ana.Document()->FindLayerById(room.layer)->Linework()->Strokes().size() == before + 1);
}

void TestDecode() {
    std::cout << "[1] Ler o pedido não calcula o traço..." << std::endl;
    for (const auto how : {LineworkInterpolation::Linear, LineworkInterpolation::Smooth}) {
        LineworkOpRequestMsg request;
        request.layer_id = 5;
        request.kind = LineworkOpKind::Add;
        request.stroke_id = 1;
        request.stroke = FarZigzag(kMaxLineworkOpNodes, how);
        const Bytes payload = Encode(request);
        QElapsedTimer t;
        t.start();
        assert(DecodeLineworkOpRequest(payload));
        std::cout << "    " << payload.size() << " bytes: " << t.elapsed() << " ms" << std::endl;
        assert(t.elapsed() < kAttackMs / 4);
    }
}

void TestRoom() {
    std::cout << "[2] Traços extremos numa sala de verdade..." << std::endl;
    Room room;
    room.Open();
    room.Attack("92 bytes, canto a canto", LineworkOpKind::Add, 1,
                Stroke({Node(0, 0), Node(kLineworkMaxAbsCoordinatePx, kLineworkMaxAbsCoordinatePx)},
                       LineworkInterpolation::Linear));
    const uint32_t mine = room.Lines().Strokes().back().id;
    room.Attack("4096 nós distantes, reta", LineworkOpKind::Add, 1, FarZigzag(kMaxLineworkOpNodes, LineworkInterpolation::Linear));
    room.Attack("4096 nós distantes, curva", LineworkOpKind::Replace, mine,
                FarZigzag(kMaxLineworkOpNodes, LineworkInterpolation::Smooth));
    LineworkStroke shifted = FarZigzag(kMaxLineworkOpNodes, LineworkInterpolation::Smooth);
    for (ControlNode& n : shifted.nodes) {
        n.position.x *= 0.5;
    }
    room.Attack("os mesmos nós, todos mudados", LineworkOpKind::Replace, mine, shifted);
    room.Attack("apagar um deles", LineworkOpKind::Remove, mine, {});
    room.Attack("rabisco grosso", LineworkOpKind::Add, 1, PageScribble(1000, kLineworkMaxWeightPx, kCanvasH));
    room.Attack("rabisco médio na mesma faixa", LineworkOpKind::Add, 1, PageScribble(300, 200, 1));
    for (int32_t ty = -1; ty <= kCanvasH / Tile::SIZE + 1; ++ty) {
        assert(!room.doc->FindLayerById(room.layer)->Grid().GetTile(-1, ty));   // nada fora da folha
    }
    AssertRoomStillWorks(room);
}

void TestStateFits() {
    std::cout << "[3] Camada que não caberia no quadro difundido é recusada, e ninguém cai..." << std::endl;
    Room room;
    room.Open();
    constexpr int kTooMany = 9;   // 8 traços de 4096 nós já passam de 1 MiB
    for (int i = 0; i < kTooMany; ++i) {
        std::vector<ControlNode> nodes;
        for (size_t n = 0; n < kMaxLineworkOpNodes; ++n) {
            nodes.push_back(Node(50 + static_cast<double>(n) * 0.1, 50 + i * 20));
        }
        room.Attack("4096 nós pertinho", LineworkOpKind::Add, 1, Stroke(std::move(nodes), LineworkInterpolation::Linear));
    }
    assert(room.rejections > 0);
    const size_t kept = room.Lines().Strokes().size();
    assert(kept > 0 && kept < static_cast<size_t>(kTooMany));
    const uint32_t first = room.Lines().Strokes().front().id;
    room.Attack("apagar abre espaço", LineworkOpKind::Remove, first, {});
    assert(room.Lines().Strokes().size() == kept - 1);
    AssertRoomStillWorks(room);
}

// O dono do documento mexe num traço desses (veio da sala ou de um arquivo).
void TestLocalEdits() {
    std::cout << "[4] Editar, apagar e desfazer um traço extremo no próprio documento..." << std::endl;
    Canvas canvas(kCanvasW, kCanvasH);
    HistoryManager history;
    const auto layer = canvas.AddLayer("Linhas", LayerType::VectorLinework);
    const int id = layer->Id();
    QElapsedTimer t;
    t.start();
    LineworkStrokeId stroke = kInvalidStrokeId;
    {
        DocumentTransaction tx(canvas, history, "Traço");
        stroke = tx.AddLineworkStroke(id, FarZigzag(3, LineworkInterpolation::Smooth));
        assert(stroke != kInvalidStrokeId);
        tx.Commit();
    }
    const uint64_t drawn = TestHash::HashCanvasPixels(canvas);
    {
        DocumentTransaction tx(canvas, history, "Apagar");
        tx.RemoveLineworkStroke(id, stroke);
        tx.Commit();
    }
    assert(layer->Grid().ActiveTileCount() == 0);
    history.Undo(canvas);
    assert(TestHash::HashCanvasPixels(canvas) == drawn);
    std::cout << "    " << t.elapsed() << " ms" << std::endl;
    assert(t.elapsed() < kAttackMs);
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    const std::string only = argc > 1 ? argv[1] : "";
    if (only.empty() || only == "1") TestDecode();
    if (only.empty() || only == "2") TestRoom();
    if (only.empty() || only == "3") TestStateFits();
    if (only.empty() || only == "4") TestLocalEdits();
    std::cout << "CoopLineworkLimits: todos os testes passaram." << std::endl;
    return 0;
}
