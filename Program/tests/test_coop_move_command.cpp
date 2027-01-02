// F14, protocolo 18 — mover camada, máscara e pasta na sala por comando: ninguém recebe pixels, todos
// chegam ao mesmo desenho, e desfazer volta. O que não dá para garantir cai nos ladrilhos.

#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "net/coop_c4_messages.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"
#include "net/coop_plane.hpp"

#include <QCoreApplication>
#include <QHostAddress>

#include <algorithm>
#include <cassert>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <memory>

using namespace Draw;
using namespace Draw::Coop;

namespace {

using OldTiles = std::unordered_map<uint64_t, TilePtr>;
constexpr const char* kPassword = "segredo123";
constexpr int kSlowChecksumMs = 600000;   // a conferência periódica não pode esconder um erro do comando

constexpr int kTimeoutMs = 15000;

bool WaitUntil(const std::function<bool()>& done) {
    return DrawTest::WaitFor(done, kTimeoutMs);
}

bool SameGrid(const SparseGrid& a, const SparseGrid& b) {
    const auto covers = [](const SparseGrid& x, const SparseGrid& y) {
        for (const auto& [key, tile] : x.Tiles()) {
            if (!tile || tile->IsCompletelyTransparent()) {
                continue;
            }
            const TilePtr other = y.SharedTile(key);
            if (!other || std::memcmp(tile->Data(), other->Data(), Tile::BYTE_SIZE) != 0) {
                return false;
            }
        }
        return true;
    };
    return covers(a, b) && covers(b, a);
}

// O desenho num instante: cada plano, com os ladrilhos divididos (quem pintar depois copia antes).
using Drawing = std::map<int32_t, SparseGrid>;
Drawing Snap(const Canvas& canvas) {
    Drawing drawing;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        drawing.emplace(layer->Id(), layer->Grid().ShareTiles());
        if (layer->HasMask()) {
            drawing.emplace(MaskPlaneOf(layer->Id()), layer->MaskGrid().ShareTiles());
        }
    }
    return drawing;
}

bool SameDrawing(const Drawing& a, const Drawing& b) {
    return a.size() == b.size() && std::all_of(a.begin(), a.end(), [&b](const auto& plane) {
        const auto other = b.find(plane.first);
        return other != b.end() && SameGrid(plane.second, other->second);
    });
}

bool SameCanvas(const Canvas& canvas, const Drawing& drawing) { return SameDrawing(Snap(canvas), drawing); }
bool SameCanvas(const Canvas& a, const Canvas& b) { return SameDrawing(Snap(a), Snap(b)); }

// Textura que não comprime: se os pixels forem no fio, a conta de bytes denuncia.
void Fill(SparseGrid& grid, int x0, int y0, int x1, int y1, uint32_t seed) {
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            seed = seed * 1664525u + 1013904223u;
            grid.SetPixel(x, y, Color32(static_cast<uint8_t>(seed >> 24), static_cast<uint8_t>(seed >> 16),
                                        static_cast<uint8_t>(seed >> 8), 255));
        }
    }
}

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    void Join(uint16_t port, const std::string& nick) {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
        ClientConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = port;
        cfg.nick = nick;
        cfg.password = kPassword;
        client->Connect(cfg);
        assert(WaitUntil([this]() { return joined; }));
    }
    Canvas& Doc() { return *client->Document(); }
};

struct Room {
    std::shared_ptr<Canvas> doc = std::make_shared<Canvas>(1000, 800, 300.0);
    CoopHost host;
    Guest ana;
    Guest bia;
    int32_t a = 0;
    int32_t b = 0;
    explicit Room(RoomMode mode = RoomMode::Free) {
        doc->AddLayer("B", LayerType::Raster);
        a = doc->GetLayer(0)->Id();
        b = doc->GetLayer(1)->Id();
        Fill(doc->FindLayerById(a)->Grid(), 300, 300, 620, 560, 7);
        Fill(doc->FindLayerById(b)->Grid(), 280, 270, 700, 500, 99);
        doc->FindLayerById(b)->EnableMask();
        Fill(doc->FindLayerById(b)->MaskGrid(), 290, 290, 600, 480, 5);
        HostConfig cfg;
        cfg.room_name = "Sala";
        cfg.nick = "Anfitriao";
        cfg.password = kPassword;
        cfg.bind_address = QHostAddress::LocalHost;
        cfg.port = 0;
        cfg.mode = mode;
        cfg.document = doc;
        cfg.timeouts.layer_checksum_ms = kSlowChecksumMs;
        QString error;
        assert(host.Start(cfg, error));
        ana.Join(host.ServerPort(), "Ana");
        bia.Join(host.ServerPort(), "Bia");
    }
    ~Room() { host.Leave(); }
    bool Same() { return SameCanvas(*doc, ana.Doc()) && SameCanvas(*doc, bia.Doc()); }
    std::vector<int> AllPlanes() const { return {a, b, MaskPlaneOf(b)}; }
};

MoveBase Grab(CoopSession& session, const std::vector<int>& planes) {
    MoveBase base;
    base.stamp = session.EditStamp();
    for (const int plane : planes) {
        base.planes.emplace_back(plane, PlaneGrid(*FindPlaneLayer(*session.Document(), plane), plane).ShareTiles());
    }
    return base;
}

// O que a ferramenta Mover faz na tela: cada plano vira o de antes deslocado.
void Shift(CoopSession& session, const MoveBase& base, PlaneMove move) {
    for (const auto& [plane, before] : base.planes) {
        PlaneGrid(*FindPlaneLayer(*session.Document(), plane), plane) = before.Translated(move.dx, move.dy);
    }
}

MoveSent Move(CoopSession& session, const std::vector<int>& planes, PlaneMove move) {
    const MoveBase base = Grab(session, planes);
    Shift(session, base, move);
    return session.SubmitMove(base, move);
}

void Paint(CoopSession& session, int32_t layer_id, int px, int py, Color32 color) {
    Layer* layer = session.Document()->FindLayerById(layer_id);
    const std::pair<int32_t, int32_t> at{px >> Tile::COORD_SHIFT, py >> Tile::COORD_SHIFT};
    const Tile* orig = std::as_const(layer->Grid()).GetTile(at.first, at.second);
    OldTiles old_tiles;
    old_tiles[SparseGrid::MakeKey(at.first, at.second)] = orig ? std::make_shared<Tile>(*orig) : nullptr;
    for (int y = py; y < py + 20; ++y) {
        for (int x = px; x < px + 20; ++x) {
            layer->Grid().SetPixel(x, y, color);
        }
    }
    session.SubmitDelta(layer_id, {at}, old_tiles);
}

// Um ladrilho inteiro de conteúdo novo: vai inteiro no fio, e por isso pode tirar outros da fila.
void PaintTile(CoopSession& session, int32_t layer_id, int32_t tx, int32_t ty, uint32_t seed) {
    SparseGrid& grid = session.Document()->FindLayerById(layer_id)->Grid();
    const Tile* orig = std::as_const(grid).GetTile(tx, ty);
    OldTiles old_tiles;
    old_tiles[SparseGrid::MakeKey(tx, ty)] = orig ? std::make_shared<Tile>(*orig) : nullptr;
    Fill(grid, tx * Tile::SIZE, ty * Tile::SIZE, (tx + 1) * Tile::SIZE, (ty + 1) * Tile::SIZE, seed);
    session.SubmitDelta(layer_id, {{tx, ty}}, old_tiles);
}

void CheckGesture(Room& room, CoopSession& who, PlaneMove move) {
    const auto before = Snap(*room.doc);
    const auto pixels = room.host.CommitCounters().pixel_bytes;
    const MoveSent sent = Move(who, room.AllPlanes(), move);
    assert(sent.any && sent.as_tiles.empty());
    assert(WaitUntil([&]() { return !SameCanvas(*room.doc, before) && room.Same() && who.CanUndoInSession(); }));
    assert(room.host.CommitCounters().pixel_bytes == pixels);   // nem um byte de desenho
    const auto moved = Snap(*room.doc);

    who.RequestUndo();
    assert(WaitUntil([&]() { return SameCanvas(*room.doc, before) && room.Same(); }));
    assert(!who.CanUndoInSession());   // camadas e máscara: um gesto só
    assert(room.host.CommitCounters().pixel_bytes == pixels);
    assert(WaitUntil([&]() { return who.CanRedoInSession(); }));
    who.RequestRedo();
    assert(WaitUntil([&]() { return SameCanvas(*room.doc, moved) && room.Same(); }));
    assert(room.host.CommitCounters().pixel_bytes == pixels);
}

void TestWholeFolder() {
    std::cout << "[pasta] Duas camadas e uma mascara: um comando, um desfazer, zero pixels\n";
    {
        Room room;
        CheckGesture(room, *room.ana.client, {37, -21});
    }
    {
        Room room;
        CheckGesture(room, room.host, {-Tile::SIZE, 13});
    }
    MoveSubmitMsg folder{1, {37, -21}, {}};
    for (int i = 0; i < 40; ++i) {
        folder.planes.push_back(i);
    }
    std::cout << "        pasta de 40 camadas: " << Encode(folder).size() << " bytes\n";
}

void TestOffSheet() {
    std::cout << "[borda] O que sai da folha volta no desfazer\n";
    for (const bool guest : {true, false}) {
        Room room;
        CoopSession& who = guest ? static_cast<CoopSession&>(*room.ana.client) : room.host;
        const auto before = Snap(*room.doc);
        assert(Move(who, room.AllPlanes(), {-450, -350}).as_tiles.empty());
        assert(WaitUntil([&]() { return !SameCanvas(*room.doc, before) && room.Same() && who.CanUndoInSession(); }));
        const auto moved = Snap(*room.doc);
        who.RequestUndo();
        assert(WaitUntil([&]() { return SameCanvas(*room.doc, before) && room.Same(); }));
        assert(WaitUntil([&]() { return who.CanRedoInSession(); }));
        who.RequestRedo();
        assert(WaitUntil([&]() { return SameCanvas(*room.doc, moved) && room.Same(); }));
    }
}

void TestPendingInk() {
    std::cout << "[a caminho] Pintar, mover e mover de novo sem esperar o anfitriao\n";
    Room room;
    const auto before = Snap(*room.doc);
    Paint(*room.ana.client, room.a, 400, 400, Color32(200, 30, 30, 255));
    (void)Move(*room.ana.client, {room.a}, {5, 0});
    (void)Move(*room.ana.client, {room.a}, {5, 3});
    Paint(*room.ana.client, room.a, 420, 420, Color32(30, 200, 30, 255));
    const auto wanted = Snap(room.ana.Doc());
    assert(WaitUntil([&]() { return SameCanvas(*room.doc, wanted) && room.Same(); }));
    for (int i = 0; i < 4; ++i) {
        room.ana.client->RequestUndo();
    }
    assert(WaitUntil([&]() { return SameCanvas(*room.doc, before) && room.Same(); }));
}

void TestOtherInk() {
    std::cout << "[outro] Desfazer o mover nao arrasta a tinta nova de outra pessoa\n";
    Room room;
    (void)Move(*room.ana.client, {room.a}, {40, 40});
    assert(WaitUntil([&]() { return room.Same() && room.ana.client->CanUndoInSession(); }));
    Paint(*room.bia.client, room.a, 900, 100, Color32(10, 20, 240, 255));
    assert(WaitUntil([&]() { return room.doc->FindLayerById(room.a)->Grid().GetPixel(905, 105).b == 240 && room.Same(); }));
    const Color32 corner = room.doc->FindLayerById(room.a)->Grid().GetPixel(340, 340);
    for (const bool undo : {true, false}) {
        undo ? room.ana.client->RequestUndo() : room.ana.client->RequestRedo();
        const int at = undo ? 300 : 340;
        assert(WaitUntil([&]() {
            const SparseGrid& grid = room.doc->FindLayerById(room.a)->Grid();
            return grid.GetPixel(at, at) == corner && grid.GetPixel(905, 105).b == 240 && room.Same();
        }));
        assert(undo ? WaitUntil([&]() { return room.ana.client->CanRedoInSession(); }) : true);
    }
}

void TestDraggingMeanwhile() {
    std::cout << "[junto] O convidado arrasta enquanto o anfitriao move a mesma camada\n";
    Room room;
    const MoveBase mine = Grab(*room.ana.client, {room.a});
    Shift(*room.ana.client, mine, {60, 0});
    (void)Move(room.host, {room.a}, {0, 70});
    // A camada daqui está no meio do arraste: o CRC não fecha e a certa chega inteira.
    assert(WaitUntil([&]() { return room.Same(); }));
    // Soltar depois disso não pode virar comando em cima de um ponto de partida velho.
    assert(room.ana.client->SubmitMove(mine, {60, 0}).as_tiles == std::vector<int32_t>{room.a});
}

void TestLateGuest() {
    std::cout << "[entrada] Quem entra no meio recebe o documento e os movers na ordem\n";
    Room room;
    Guest caio;
    QObject::connect(caio.client.get(), &CoopClient::joined, [&caio]() { caio.joined = true; });
    ClientConfig cfg;
    cfg.host = "127.0.0.1";
    cfg.port = room.host.ServerPort();
    cfg.nick = "Caio";
    cfg.password = kPassword;
    caio.client->Connect(cfg);
    int moves = 0;
    while (!caio.joined && moves < 2000) {
        (void)Move(room.host, {room.a, room.b}, {moves % 2 == 0 ? 3 : -3, 0});
        ++moves;
        DrawTest::PumpEventsFor(3);
    }
    (void)Move(room.host, {room.a}, {9, 9});
    assert(WaitUntil([&]() { return caio.joined && room.Same() && SameCanvas(*room.doc, caio.Doc()); }));
}

void TestDroppedGuest() {
    std::cout << "[queda] Edicoes antes e depois do mover ficam na fila de quem caiu, sem trocar de lado\n";
    Room room;
    const uint16_t ana_id = room.ana.client->LocalPeerId();
    bool away = false;
    QObject::connect(room.bia.client.get(), &CoopSession::remotePeerLink, [&away](quint16, bool online) { away = !online; });
    room.host.DebugDropPeer(ana_id);
    room.ana.client->DebugDropConnection();
    assert(WaitUntil([&]() { return away; }));   // daqui até o fim das edições o laço de eventos não roda
    assert(room.ana.client->IsReconnecting());
    const size_t dropped = room.host.CommitCounters().superseded_tiles;
    // O mesmo ladrilho pintado dos dois lados do mover: o de depois não pode apagar da fila o de antes,
    // que é o que o mover vai deslocar na tela dela.
    PaintTile(room.host, room.a, 1, 1, 11);
    assert(Move(room.host, {room.a}, {100, 40}).as_tiles.empty());
    PaintTile(room.host, room.a, 1, 1, 12);
    assert(room.host.CommitCounters().superseded_tiles == dropped);   // o de antes do mover ficou
    PaintTile(room.host, room.a, 1, 1, 13);
    assert(room.host.CommitCounters().superseded_tiles > dropped);   // entre dois depois do mover, vale o último
    (void)Move(*room.ana.client, {room.b}, {0, 25});   // o dela também espera a volta
    room.host.RequestUndo();
    assert(WaitUntil([&]() {
        return !room.ana.client->IsReconnecting() && room.ana.client->QueuedActions() == 0 && room.Same();
    }));
    assert(room.ana.client->DiffResyncRequests() == 0);   // certo pela fila, não por ter pedido de novo
}

void TestPermission() {
    std::cout << "[permissao] Camada de outro: recusado, e a tela volta\n";
    Room room(RoomMode::PerLayer);
    const auto before = Snap(*room.doc);
    bool rejected = false;
    QObject::connect(room.ana.client.get(), &CoopSession::editRejected, [&rejected]() { rejected = true; });
    (void)Move(*room.ana.client, {room.a}, {50, 50});
    assert(WaitUntil([&]() { return rejected && room.Same(); }));
    assert(SameCanvas(*room.doc, before));
}

void TestMessages() {
    std::cout << "[mensagem] Ida e volta, e o que e recusado\n";
    const MoveSubmitMsg good{9, {-5, 7}, {3, MaskPlaneOf(3)}};
    const auto back = DecodeMoveSubmit(Encode(good));
    assert(back && back->client_ref == 9 && back->move.dx == -5 && back->move.dy == 7 && back->planes == good.planes);
    assert(!DecodeMoveSubmit(Encode(MoveSubmitMsg{9, {1, 0}, {3, 3}})));   // repetido
    assert(!DecodeMoveSubmit(Encode(MoveSubmitMsg{9, {0, 0}, {3}})));
    assert(!DecodeMoveSubmit(Encode(MoveSubmitMsg{9, {kMaxMoveOffsetPx + 1, 0}, {3}})));
    assert(!DecodeMoveSubmit(Encode(MoveSubmitMsg{9, {1, 0}, {}})));
    Bytes cut = Encode(good);
    cut.pop_back();
    assert(!DecodeMoveSubmit(cut));
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    TestMessages();
    TestWholeFolder();
    TestOffSheet();
    TestPendingInk();
    TestOtherInk();
    TestDraggingMeanwhile();
    TestLateGuest();
    TestDroppedGuest();
    TestPermission();
    std::cout << "CoopMoveCommand: todos os testes passaram." << std::endl;
    return 0;
}
