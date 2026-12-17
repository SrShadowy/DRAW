// Draw Coop, protocolo 10 — o que a fila da sala carrega. Com anfitrião e convidados de verdade
// (TCP em 127.0.0.1), sobre uma camada já pintada:
//  - quem pintou recebe só uma confirmação (traço e edição inteira); quem assiste recebe os pixels;
//  - se o que o autor tem não é o do anfitrião, ele pede só os ladrilhos que não fecharam;
//  - ladrilho que espera na fila sai quando um commit mais novo o traz inteiro, e todos terminam
//    iguais, com conexão e para quem caiu e voltou;
//  - desfazer e refazer vão como diferença;
//  - a conferência periódica não pede a camada à toa no meio de muitos gestos dos dois lados.

#include "brush/brush_engine.hpp"
#include "canvas_pixel_hash.hpp"
#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "net/coop_client.hpp"
#include "net/coop_edit_messages.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 15000;
constexpr char kPassword[] = "tinta";
constexpr int kCanvasSize = 512;   // 2 x 2 ladrilhos
constexpr size_t kSheetTiles = 4;
constexpr int kStrokePoints = 20;
constexpr int kRepaints = 6;
constexpr int kFastChecksumMs = 15;
constexpr int kConstantChecksumMs = 1;
constexpr int kMixedRounds = 25;
constexpr size_t kConfirmationBytes = 64;   // um quadro de confirmação cabe folgado aqui
constexpr uint32_t kNoiseMul = 2654435761u;
constexpr int kNoiseShift = 13;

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

uint64_t Hash(const Canvas& canvas) {
    return TestHash::HashCanvasPixels(canvas);
}

// Cor sem relação com a do vizinho: o ladrilho inteiro quase não compacta.
void FillNoise(Layer& layer, uint32_t seed) {
    for (int y = 0; y < kCanvasSize; ++y) {
        for (int x = 0; x < kCanvasSize; ++x) {
            uint32_t h = (static_cast<uint32_t>(x) * kNoiseMul) ^ (static_cast<uint32_t>(y) * (kNoiseMul >> 1)) ^ seed;
            h ^= h >> kNoiseShift;
            h *= kNoiseMul;
            layer.Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(h), static_cast<uint8_t>(h >> 8),
                                                static_cast<uint8_t>(h >> 16), 255));
        }
    }
}

// `before_end` roda com o traço ainda aberto (a caneta parada na folha).
void PenStroke(CoopSession& session, int32_t layer_id, Vec2 from, Vec2 to,
               const std::function<void()>& before_end = {}) {
    BrushParams pen;
    pen.size = 12;
    pen.hardness = 0.8;
    pen.spacing = 0.1;
    pen.stabilizer = StabilizerLevel::Off;
    const Color32 ink(20, 20, 20, 255);
    Canvas& doc = *session.Document();
    BrushEngine engine;
    engine.SetParams(pen);
    engine.SetActiveColor(ink);
    engine.SetStabilizerLevel(0);
    engine.SetTargetLayerId(layer_id);
    const auto point = [&](int i) {
        return StrokePoint(from + (to - from) * (static_cast<double>(i) / (kStrokePoints - 1)), 0.8, 0.0, 0.0, i * 16.0);
    };
    engine.BeginStroke(doc, point(0));
    const uint32_t ref = session.BeginLocalStroke(layer_id, pen, ink, point(0));
    session.TrackLocalStroke(ref, layer_id, &engine.StrokeOldTiles());
    for (int i = 1; i < kStrokePoints; ++i) {
        engine.UpdateStroke(doc, point(i));
        session.AddLocalPoint(ref, point(i));
    }
    if (before_end) {
        before_end();
    }
    engine.EndStroke(doc);
    session.EndLocalStroke(ref, layer_id, engine.StrokeOldTiles());
}

// Muda a folha inteira de uma vez (colar, filtro), mandada como uma edição só.
void RepaintSheet(CoopSession& session, int32_t layer_id, uint32_t seed) {
    Layer& layer = *session.Document()->FindLayerById(layer_id);
    TileList tiles;
    OldTiles old_tiles;
    for (const auto& [key, tile] : layer.Grid().Tiles()) {
        tiles.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        old_tiles[key] = std::make_shared<Tile>(*tile);
    }
    FillNoise(layer, seed);
    session.SubmitDelta(layer_id, tiles, old_tiles, false);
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
    [[nodiscard]] Canvas& Doc() const { return *client->Document(); }
};

struct Room {
    std::shared_ptr<Canvas> doc = std::make_shared<Canvas>(kCanvasSize, kCanvasSize, 300.0);
    CoopHost host;
    Guest ana;
    Guest bia;
    int32_t layer = 0;
    explicit Room(int checksum_ms = 0) {
        FillNoise(*doc->GetLayer(0), 1);
        layer = doc->GetLayer(0)->Id();
        HostConfig cfg;
        cfg.room_name = "Sala";
        cfg.nick = "Anfitriao";
        cfg.password = kPassword;
        cfg.bind_address = QHostAddress::LocalHost;
        cfg.port = 0;
        cfg.mode = RoomMode::Free;
        cfg.document = doc;
        if (checksum_ms > 0) {
            cfg.timeouts.layer_checksum_ms = checksum_ms;
        }
        QString error;
        const bool started = host.Start(cfg, error);
        assert(started);
        ana.Join(host.ServerPort(), "Ana");
        bia.Join(host.ServerPort(), "Bia");
    }
    [[nodiscard]] bool AllSame() const {
        const uint64_t h = Hash(*doc);
        return Hash(ana.Doc()) == h && Hash(bia.Doc()) == h;
    }
    [[nodiscard]] size_t TileRequests() const {
        return ana.client->DiffResyncRequests() + bia.client->DiffResyncRequests();
    }
    [[nodiscard]] size_t LayerRequests() const {
        return ana.client->ChecksumResyncRequests() + bia.client->ChecksumResyncRequests();
    }
};

void TestAuthorGetsOnlyAConfirmation() {
    std::cout << "[confirmacao] quem pintou recebe só a conferência; quem assiste recebe os pixels\n";
    Room room;
    PenStroke(*room.ana.client, room.layer, Vec2(40, 40), Vec2(200, 180));   // um ladrilho
    assert(WaitUntil([&]() { return room.ana.client->CanUndoInSession() && room.AllSame(); }));
    const size_t after_stroke = room.host.CommitCounters().confirmed_tiles;
    assert(after_stroke >= 1);

    RepaintSheet(*room.ana.client, room.layer, 2);
    assert(WaitUntil([&]() { return room.AllSame(); }));
    assert(WaitUntil([&]() { return room.host.CommitCounters().confirmed_tiles == after_stroke + kSheetTiles; }));
    assert(room.TileRequests() == 0);

    // O gesto continua desfazível para quem o fez, e volta igual para todos.
    room.ana.client->RequestUndo();
    assert(WaitUntil([&]() { return room.ana.client->CanRedoInSession() && room.AllSame(); }));
    // O anfitrião não é convidado de ninguém: os traços dele vão com os pixels para todos.
    PenStroke(room.host, room.layer, Vec2(300, 60), Vec2(460, 200));
    assert(WaitUntil([&]() { return room.AllSame(); }));
    assert(room.host.CommitCounters().confirmed_tiles == after_stroke + kSheetTiles);

    CommitTileMsg same;
    same.encoding = TileEncoding::Same;
    assert(EncodeFrame(MsgType::CommitTile, Encode(same)).size() <= kConfirmationBytes);
    room.host.Leave();
}

void TestWrongPreviewAsksOnlyForItsTiles() {
    std::cout << "[conferencia] prévia diferente da do anfitrião: pede só o ladrilho que não fechou\n";
    Room room;
    // O documento da Ana sai do da sala sem a sala saber, no ladrilho em que ela vai riscar.
    room.ana.Doc().FindLayerById(room.layer)->Grid().SetPixel(100, 100, Color32(255, 0, 255, 255));
    PenStroke(*room.ana.client, room.layer, Vec2(40, 40), Vec2(120, 60));
    assert(WaitUntil([&]() { return room.ana.client->DiffResyncRequests() == 1 && room.AllSame(); }));
    assert(room.LayerRequests() == 0 && room.bia.client->DiffResyncRequests() == 0);
    room.host.Leave();
}

void TestNewerCommitEmptiesTheQueue() {
    std::cout << "[fila] a mesma folha refeita várias vezes: só a última espera para ir\n";
    Room room;
    // Sem voltar ao laço de eventos nada sai do lugar: é a fila de uma conexão lenta.
    for (int i = 0; i < kRepaints; ++i) {
        RepaintSheet(room.host, room.layer, 10 + static_cast<uint32_t>(i));
        PenStroke(room.host, room.layer, Vec2(40, 40 + i * 20), Vec2(470, 60 + i * 20));
    }
    // De cada participante saem os ladrilhos de quase todas as versões velhas (o primeiro já estava
    // saindo). A folha vai inteira e o traço por cima dela, como diferença.
    const size_t superseded = room.host.CommitCounters().superseded_tiles;
    std::cout << "  ladrilhos tirados da fila (2 participantes): " << superseded << "\n";
    assert(superseded >= 2 * (kRepaints - 2) * kSheetTiles);
    assert(WaitUntil([&]() { return room.AllSame(); }));
    assert(room.TileRequests() == 0);

    for (int i = 0; i < kRepaints * 2; ++i) {   // a fila de desfazer não perdeu nenhum passo
        assert(room.host.CanUndoInSession());
        room.host.RequestUndo();
    }
    assert(!room.host.CanUndoInSession());
    auto original = std::make_shared<Canvas>(kCanvasSize, kCanvasSize, 300.0);
    FillNoise(*original->GetLayer(0), 1);
    assert(WaitUntil([&]() { return room.AllSame() && Hash(*room.doc) == Hash(*original); }));
    room.host.Leave();
}

void TestQueueOfWhoFellIsCleanedToo() {
    std::cout << "[queda] quem caiu volta e recebe só o que ainda vale\n";
    Room room;
    bool back = false;
    QObject::connect(&room.host, &CoopSession::remotePeerLink, [&](quint16, bool online) { back = back || online; });
    room.ana.client->DebugDropConnection();
    const size_t before = room.host.CommitCounters().superseded_tiles;
    for (int i = 0; i < kRepaints; ++i) {
        RepaintSheet(room.host, room.layer, 30 + static_cast<uint32_t>(i));
        DrawTest::PumpEventsFor(2);
    }
    assert(WaitUntil([&]() { return back && room.AllSame(); }));
    assert(room.host.CommitCounters().superseded_tiles > before);
    assert(room.TileRequests() == 0);
    // A contagem do fluxo confiável seguiu certa: a sala continua funcionando nos dois sentidos.
    PenStroke(*room.ana.client, room.layer, Vec2(40, 300), Vec2(400, 460));
    assert(WaitUntil([&]() { return room.ana.client->CanUndoInSession() && room.AllSame(); }));
    room.host.Leave();
}

void TestUndoAndRedoGoAsDiff() {
    std::cout << "[desfazer] desfazer e refazer pesam como o traço, não como o ladrilho\n";
    Room room;
    PenStroke(room.host, room.layer, Vec2(40, 40), Vec2(460, 420));
    assert(WaitUntil([&]() { return room.AllSame(); }));
    const CoopHost::CommitTileCounters stroke = room.host.CommitCounters();
    room.host.RequestUndo();
    assert(WaitUntil([&]() { return room.AllSame(); }));
    const CoopHost::CommitTileCounters undo = room.host.CommitCounters();
    assert(undo.full_tiles == stroke.full_tiles && undo.diff_tiles > stroke.diff_tiles);
    assert(undo.pixel_bytes - stroke.pixel_bytes == stroke.pixel_bytes);   // a mesma diferença
    room.host.RequestRedo();
    assert(WaitUntil([&]() { return room.AllSame(); }));
    assert(room.host.CommitCounters().full_tiles == stroke.full_tiles);

    // Do lado de um convidado, o mesmo. O passo guarda o nome e a camada, feito e desfeito.
    room.ana.client->NameNextEdit("Caneta");
    PenStroke(*room.ana.client, room.layer, Vec2(460, 40), Vec2(40, 420));
    assert(WaitUntil([&]() { return room.ana.client->CanUndoInSession(); }));
    SessionHistory steps = room.ana.client->OwnHistory();
    assert(steps.done.size() == 1 && steps.undone.empty());   // os do anfitrião não aparecem
    assert(steps.done.front().name == "Caneta" && steps.done.front().layer_id == room.layer);
    room.ana.client->RequestUndo();
    assert(WaitUntil([&]() { return room.ana.client->CanRedoInSession() && room.AllSame(); }));
    steps = room.ana.client->OwnHistory();
    assert(steps.done.empty() && steps.undone.size() == 1 && steps.undone.front().name == "Caneta");
    assert(room.host.OwnHistory().done.size() == 1 && room.host.OwnHistory().done.front().name == "Traço");
    assert(room.host.CommitCounters().full_tiles == stroke.full_tiles);
    assert(room.TileRequests() == 0);
    room.host.Leave();
}

void TestChecksumWaitsForMyOwnEdits() {
    std::cout << "[conferencia periodica] chega com uma edição minha ainda a caminho: não pede a camada\n";
    Room room(kConstantChecksumMs);
    // Edições pesadas: enquanto a folha sobe em pedaços, o anfitrião manda conferências do documento
    // de antes dela.
    for (int i = 0; i < kRepaints * 2; ++i) {
        RepaintSheet(*room.ana.client, room.layer, 50 + static_cast<uint32_t>(i));
        DrawTest::PumpEventsFor(3);
    }
    assert(WaitUntil([&]() { return room.AllSame(); }));
    assert(room.ana.client->ChecksumResyncRequests() == 0);
    assert(room.TileRequests() == 0);

    // Traço aberto, de convidado e do anfitrião: a tinta já está no documento da sala, mas quem
    // assiste ainda não a recebeu. A conferência espera o traço acabar.
    const auto hold = []() { DrawTest::PumpEventsFor(60); };
    PenStroke(*room.ana.client, room.layer, Vec2(40, 40), Vec2(460, 200), hold);
    assert(WaitUntil([&]() { return room.AllSame(); }));
    PenStroke(room.host, room.layer, Vec2(40, 240), Vec2(460, 400), hold);
    assert(WaitUntil([&]() { return room.AllSame(); }));
    assert(room.LayerRequests() == 0 && room.TileRequests() == 0);
    room.host.Leave();
}

void TestChecksumDoesNotAskInVain() {
    std::cout << "[conferencia periodica] muitos gestos dos dois lados: ninguém pede a camada à toa\n";
    Room room(kFastChecksumMs);
    for (int i = 0; i < kMixedRounds; ++i) {
        const double y = 20 + (i * 37) % 200;
        PenStroke(*room.ana.client, room.layer, Vec2(20, y), Vec2(230, y + 20));              // à esquerda
        PenStroke(room.host, room.layer, Vec2(290, y), Vec2(490, y + 20));                    // à direita
        if (i % 5 == 0) {
            room.host.RequestUndo();
        }
        DrawTest::PumpEventsFor(4);
    }
    assert(WaitUntil([&]() { return room.AllSame(); }));
    DrawTest::PumpEventsFor(kFastChecksumMs * 6);   // algumas conferências com tudo parado
    assert(room.AllSame());
    assert(room.LayerRequests() == 0 && room.TileRequests() == 0);

    // A conferência continua valendo: uma divergência de verdade é achada e consertada.
    room.bia.Doc().FindLayerById(room.layer)->Grid().SetPixel(5, 5, Color32(1, 2, 3, 255));
    assert(!room.AllSame());
    assert(WaitUntil([&]() { return room.AllSame(); }));
    assert(room.bia.client->ChecksumResyncRequests() >= 1);
    room.host.Leave();
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    TestAuthorGetsOnlyAConfirmation();
    TestWrongPreviewAsksOnlyForItsTiles();
    TestNewerCommitEmptiesTheQueue();
    TestQueueOfWhoFellIsCleanedToo();
    TestUndoAndRedoGoAsDiff();
    TestChecksumWaitsForMyOwnEdits();
    TestChecksumDoesNotAskInVain();
    std::cout << "CoopQueue OK\n";
    return 0;
}
