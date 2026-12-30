// F25 na sala — a máscara da camada pela REDE (loopback TCP), com anfitrião e dois convidados: criar,
// pintar, desligar, unir, excluir, desfazer e refazer, entrada tardia, permissão, conflito, máscara
// tirada no meio de um traço, duplicar, mesclar e conferência. Critério: todos terminam com os
// mesmos pixels, a mesma máscara e o mesmo estado dela.

#include "brush/brush_engine.hpp"
#include "canvas_pixel_hash.hpp"
#include "core/canvas/canvas.hpp"
#include "core/layers/layer_mask.hpp"
#include "core/linework/linework_model.hpp"
#include "core/linework/linework_rasterizer.hpp"
#include "event_wait.hpp"
#include "net/coop_c4_messages.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"
#include "net/coop_plane.hpp"
#include "net/coop_tiles.hpp"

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

constexpr int kWaitMs = 8000;
constexpr int kQuickChecksumMs = 100;
constexpr int kNoChecksumMs = 600000;   // a conferência não pode esconder uma divergência
constexpr char kPassword[] = "tinta";
constexpr Color32 kBlack(0, 0, 0, 255);
constexpr Color32 kWhite(255, 255, 255, 255);
constexpr Color32 kBlue(30, 80, 220, 255);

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

// Pixels, máscara e estado de todas as camadas.
uint64_t HashRoom(const Canvas& canvas) {
    uint64_t h = TestHash::HashCanvasPixels(canvas);
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer& layer = *canvas.GetLayer(i);
        h = h * 1099511628211ULL + ComputeLayerCrc32(layer);
        h = h * 1099511628211ULL + ComputePlaneCrc32(layer, MaskPlaneOf(layer.Id()));
    }
    return h;
}

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    int rejections = 0;
    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
        QObject::connect(client.get(), &CoopSession::editRejected, [this](const QString&) { ++rejections; });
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

// De quem é a máscara no teste: da camada comum, da pasta ou de uma camada de Linework.
enum class MaskOwner { Raster, Folder, Linework };

void AddLineworkStroke(Layer& layer) {
    LineworkStroke stroke;
    for (const Vec2 at : {Vec2(40, 80), Vec2(560, 320)}) {
        ControlNode node;
        node.position = at;
        node.pressure = 1.0f;
        node.weight = 20.0f;
        node.color = kBlue;
        stroke.nodes.push_back(node);
    }
    assert(layer.Linework()->AddStroke(stroke) != kInvalidStrokeId);
}

struct Room {
    std::shared_ptr<Canvas> doc = std::make_shared<Canvas>(600, 400, 300.0);
    CoopHost host;
    Guest ana;
    Guest bia;
    int32_t layer = 0;
    int32_t mask = 0;
    int32_t folder = 0;     // só com MaskOwner::Folder; a camada fica dentro
    int32_t linework = 0;   // só com MaskOwner::Linework

    explicit Room(RoomMode mode = RoomMode::Free, int checksum_ms = kNoChecksumMs,
                  MaskOwner owner = MaskOwner::Raster) {
        for (int y = 20; y < 380; ++y) {
            for (int x = 20; x < 580; ++x) {
                doc->ActiveLayer()->Grid().SetPixel(x, y, kBlue);
            }
        }
        layer = doc->ActiveLayer()->Id();
        mask = MaskPlaneOf(layer);
        if (owner == MaskOwner::Folder) {
            folder = doc->AddFolder("Pasta")->Id();
            doc->FindLayerById(layer)->SetParentFolderId(folder);
        }
        if (owner == MaskOwner::Linework) {
            Layer& lines = *doc->AddLayer("Linhas", LayerType::VectorLinework);
            AddLineworkStroke(lines);
            RasterizeLineworkInCanvas(*lines.Linework(), lines.Grid(), doc->Width(), doc->Height());
            linework = lines.Id();
        }
        HostConfig cfg;
        cfg.room_name = "Sala";
        cfg.nick = "Anfitriao";
        cfg.password = kPassword;
        cfg.bind_address = QHostAddress::LocalHost;
        cfg.port = 0;
        cfg.mode = mode;
        cfg.document = doc;
        cfg.timeouts.layer_checksum_ms = checksum_ms;
        QString error;
        assert(host.Start(cfg, error));
        ana.Join(host.ServerPort(), "Ana");
        bia.Join(host.ServerPort(), "Bia");
        assert(WaitUntil([&]() { return ana.client->Mode() == mode && bia.client->Mode() == mode; }));
    }
    ~Room() { host.Leave(); }

    [[nodiscard]] bool Same() const {
        const uint64_t h = HashRoom(*doc);
        return HashRoom(*ana.client->Document()) == h && HashRoom(*bia.client->Document()) == h;
    }
    [[nodiscard]] bool Is(uint64_t h) const { return HashRoom(*doc) == h && Same(); }
    // Espera o anfitrião chegar a um estado diferente de `h` e todos ficarem iguais a ele.
    uint64_t SettleFrom(uint64_t h) const {
        assert(WaitUntil([&]() { return HashRoom(*doc) != h && Same(); }));
        return HashRoom(*doc);
    }
    [[nodiscard]] Layer& HostLayer() const { return *doc->FindLayerById(layer); }
};

Layer& LayerOf(CoopSession& session, int32_t id) {
    Layer* layer = session.Document()->FindLayerById(id);
    assert(layer);
    return *layer;
}

// O mesmo que o painel faz: a operação no documento local e o passo que ela deixou, para a sala.
void EditMask(CoopSession& session, int32_t id, bool (*operation)(Canvas&, HistoryManager&, int)) {
    Layer& layer = LayerOf(session, id);
    HistoryManager history;
    const MaskState before = MaskStateOf(layer);
    assert(operation(*session.Document(), history, id));
    const HistoryItem& step = history.UndoItems().back();
    const auto send = [&](int32_t plane, const auto& tiles, bool join, const MaskChange& change) {
        TileList list;
        for (const auto& [key, tile] : tiles) {
            list.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        }
        session.SubmitDelta(plane, list, OldTiles(tiles.begin(), tiles.end()), join, change);
    };
    if (!step.old_tiles.empty()) {
        send(id, step.old_tiles, false, {});
    }
    const MaskState after = MaskStateOf(layer);
    send(MaskPlaneOf(id), step.old_mask_tiles, !step.old_tiles.empty(),
         before == after ? MaskChange{} : MaskChange{before, after});
}

BrushParams Pen() {
    BrushParams p;
    p.size = 40.0;
    p.hardness = 0.7;
    p.spacing = 0.1;
    p.stabilizer = StabilizerLevel::Off;
    return p;
}

// Traço pela interface: prévia no documento local e os mesmos pontos para a sessão.
struct LiveStroke {
    CoopSession& session;
    int32_t plane;
    BrushEngine engine;
    uint32_t ref = 0;

    LiveStroke(CoopSession& s, int32_t p, Color32 color, Vec2 at) : session(s), plane(p) {
        engine.SetParams(Pen());
        engine.SetActiveColor(color);
        engine.SetStabilizerLevel(0);
        engine.SetTargetLayerId(LayerOfPlane(plane));
        engine.SetPaintsMask(IsMaskPlane(plane));
        const StrokePoint first(at, 0.8, 0.0, 0.0, 0.0);
        engine.BeginStroke(*session.Document(), first);
        ref = session.BeginLocalStroke(plane, Pen(), color, first);
        session.TrackLocalStroke(ref, plane, &engine.StrokeOldTiles());
    }
    void LineTo(Vec2 from, Vec2 to) {
        constexpr int kSteps = 20;
        for (int i = 1; i <= kSteps; ++i) {
            const double t = static_cast<double>(i) / kSteps;
            const StrokePoint pt(Vec2(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t), 0.8, 0.0, 0.0,
                                 i * 16.0);
            engine.UpdateStroke(*session.Document(), pt);
            session.AddLocalPoint(ref, pt);
        }
    }
    void End() {
        engine.EndStroke(*session.Document());
        session.EndLocalStroke(ref, plane, engine.StrokeOldTiles());
    }
};

void Stroke(CoopSession& session, int32_t plane, Color32 color, Vec2 from, Vec2 to) {
    LiveStroke stroke(session, plane, color, from);
    stroke.LineTo(from, to);
    stroke.End();
}

void UndoAndWait(const Room& room, CoopSession& who, uint64_t expected) {
    assert(WaitUntil([&]() { return who.CanUndoInSession(); }));
    who.RequestUndo();
    assert(WaitUntil([&]() { return room.Is(expected); }));
}

void RedoAndWait(const Room& room, CoopSession& who, uint64_t expected) {
    assert(WaitUntil([&]() { return who.CanRedoInSession(); }));
    who.RequestRedo();
    assert(WaitUntil([&]() { return room.Is(expected); }));
}

// Criar (só o estado), pintar escondendo e mostrando, desligar; tudo desfeito e refeito em ordem.
void TestLifecycle(bool by_host, MaskOwner owner = MaskOwner::Raster) {
    std::cout << (by_host ? "[anfitrião]" : "[convidado]") << " criar, pintar, desligar, desfazer e refazer\n";
    Room room(RoomMode::Free, kNoChecksumMs, owner);
    CoopSession& who = by_host ? static_cast<CoopSession&>(room.host) : *room.ana.client;
    if (owner != MaskOwner::Raster) {   // as mesmas mensagens, com o id da pasta ou do Linework
        room.layer = owner == MaskOwner::Folder ? room.folder : room.linework;
        room.mask = MaskPlaneOf(room.layer);
    }
    const uint64_t plain = HashRoom(*room.doc);
    assert(room.Same());

    EditMask(who, room.layer, &LayerMaskOps::Add);
    const uint64_t created = room.SettleFrom(plain);
    assert(room.HostLayer().HasMask() && LayerOf(*room.bia.client, room.layer).MaskHides());

    const uint32_t pixels = ComputeLayerCrc32(room.HostLayer());
    Stroke(who, room.mask, kBlack, Vec2(60, 60), Vec2(500, 330));
    const uint64_t hidden = room.SettleFrom(created);
    assert(ComputeLayerCrc32(room.HostLayer()) == pixels);   // a pintura não muda
    assert(room.HostLayer().MaskGrid().ActiveTileCount() > 1);

    Stroke(who, room.mask, kWhite, Vec2(200, 100), Vec2(300, 300));   // branco volta a mostrar
    const uint64_t revealed = room.SettleFrom(hidden);

    EditMask(who, room.layer, &LayerMaskOps::Deactivate);
    const uint64_t off = room.SettleFrom(revealed);
    assert(!LayerOf(*room.bia.client, room.layer).MaskHides());

    UndoAndWait(room, who, revealed);
    UndoAndWait(room, who, hidden);
    UndoAndWait(room, who, created);
    UndoAndWait(room, who, plain);
    assert(!LayerOf(*room.ana.client, room.layer).HasMask() && !who.CanUndoInSession());
    RedoAndWait(room, who, created);
    RedoAndWait(room, who, hidden);
    RedoAndWait(room, who, revealed);
    RedoAndWait(room, who, off);
    assert(room.ana.rejections == 0 && room.bia.rejections == 0);
}

// Unir mexe nos pixels e na máscara: um Ctrl+Z só. Excluir devolve os ladrilhos ao desfazer.
void TestApplyAndRemove(bool by_host) {
    std::cout << (by_host ? "[anfitrião]" : "[convidado]") << " unir à camada e excluir são um passo cada\n";
    Room room;
    CoopSession& who = by_host ? static_cast<CoopSession&>(room.host) : *room.ana.client;
    const uint64_t plain = HashRoom(*room.doc);
    EditMask(who, room.layer, &LayerMaskOps::AddHidingAll);
    const uint64_t hiding = room.SettleFrom(plain);
    Stroke(who, room.mask, kWhite, Vec2(60, 60), Vec2(500, 330));
    const uint64_t masked = room.SettleFrom(hiding);

    EditMask(who, room.layer, &LayerMaskOps::Apply);
    assert(WaitUntil([&]() { return !room.HostLayer().HasMask() && room.Same(); }));
    const uint64_t applied = HashRoom(*room.doc);
    UndoAndWait(room, who, masked);
    RedoAndWait(room, who, applied);
    UndoAndWait(room, who, masked);

    EditMask(who, room.layer, &LayerMaskOps::Invert);
    const uint64_t inverted = room.SettleFrom(masked);
    EditMask(who, room.layer, &LayerMaskOps::Remove);
    const uint64_t removed = room.SettleFrom(inverted);
    assert(removed == plain);
    UndoAndWait(room, who, inverted);
    UndoAndWait(room, who, masked);
}

// Pintura e máscara no mesmo ladrilho, ao mesmo tempo: planos separados, ninguém perde nada.
void TestSimultaneous() {
    std::cout << "[ao mesmo tempo] um pinta na máscara e outro na camada, no mesmo lugar\n";
    Room room;
    const uint64_t plain = HashRoom(*room.doc);
    EditMask(room.host, room.layer, &LayerMaskOps::Add);
    (void)room.SettleFrom(plain);
    Stroke(*room.ana.client, room.mask, kBlack, Vec2(60, 60), Vec2(500, 330));
    Stroke(*room.bia.client, room.layer, Color32(220, 40, 40, 255), Vec2(60, 330), Vec2(500, 60));
    Stroke(room.host, room.mask, kBlack, Vec2(300, 40), Vec2(300, 360));
    Stroke(*room.bia.client, room.mask, kWhite, Vec2(40, 200), Vec2(560, 200));
    Stroke(*room.ana.client, room.layer, Color32(40, 200, 40, 255), Vec2(250, 60), Vec2(350, 330));
    assert(WaitUntil([&]() {
        return room.ana.client->CanUndoInSession() && room.bia.client->CanUndoInSession() && room.Same();
    }));
    DrawTest::PumpEventsFor(100);
    assert(room.Same() && room.ana.rejections == 0 && room.bia.rejections == 0);
}

// Ana exclui a máscara sem ter visto o que Bia pintou nela: o pedido é recusado e nada se perde.
void TestRemoveLosesToNewPaint() {
    std::cout << "[conflito] excluir a máscara que outro acabou de pintar é recusado\n";
    Room room;
    const uint64_t plain = HashRoom(*room.doc);
    EditMask(room.host, room.layer, &LayerMaskOps::Add);
    const uint64_t created = room.SettleFrom(plain);
    // O anfitrião pinta já; o convidado, sem rodar o laço de eventos, exclui o que ainda vê vazio.
    Stroke(room.host, room.mask, kBlack, Vec2(60, 60), Vec2(500, 330));
    EditMask(*room.ana.client, room.layer, &LayerMaskOps::Remove);
    assert(WaitUntil([&]() { return room.ana.rejections == 1; }));
    assert(WaitUntil([&]() { return room.Same(); }));
    assert(room.HostLayer().HasMask() && HashRoom(*room.doc) != created);
    assert(room.HostLayer().MaskGrid().ActiveTileCount() > 1);

    // Desligar o que já foi excluído também não ressuscita a máscara.
    EditMask(room.host, room.layer, &LayerMaskOps::Remove);
    EditMask(*room.ana.client, room.layer, &LayerMaskOps::Deactivate);
    assert(WaitUntil([&]() { return room.ana.rejections == 2 && room.Is(plain); }));
}

// O anfitrião tira a máscara com o traço do convidado aberto nela: o que veio depois não sobra.
void TestRemovedUnderStroke() {
    std::cout << "[no meio do traço] a máscara sai e o traço nela é descartado em todos\n";
    Room room;
    const uint64_t plain = HashRoom(*room.doc);
    EditMask(room.host, room.layer, &LayerMaskOps::Add);
    (void)room.SettleFrom(plain);
    LiveStroke stroke(*room.ana.client, room.mask, kBlack, Vec2(60, 60));
    stroke.LineTo(Vec2(60, 60), Vec2(250, 60));
    assert(WaitUntil([&]() { return room.HostLayer().MaskGrid().ActiveTileCount() > 0; }));
    EditMask(room.host, room.layer, &LayerMaskOps::Remove);
    DrawTest::PumpEventsFor(50);
    stroke.LineTo(Vec2(250, 60), Vec2(500, 330));
    stroke.End();
    assert(WaitUntil([&]() { return room.Is(plain); }));
    DrawTest::PumpEventsFor(100);
    assert(room.Is(plain) && !room.ana.client->CanUndoInSession());

    // Uma máscara nova começa limpa em todos.
    EditMask(*room.bia.client, room.layer, &LayerMaskOps::Add);
    assert(WaitUntil([&]() { return room.HostLayer().HasMask() && room.Same(); }));
    assert(LayerOf(*room.ana.client, room.layer).MaskGrid().ActiveTileCount() == 0);
}

// Na camada do anfitrião, com cada um nas suas: nem criar a máscara nem pintar nela.
void TestPermission() {
    std::cout << "[permissão] a máscara segue o dono da camada\n";
    Room room(RoomMode::PerLayer);
    const uint64_t plain = HashRoom(*room.doc);
    assert(!room.ana.client->CanEditLayer(room.mask));
    EditMask(*room.ana.client, room.layer, &LayerMaskOps::AddHidingAll);
    assert(WaitUntil([&]() { return room.ana.rejections == 1 && room.Is(plain); }));
    EditMask(room.host, room.layer, &LayerMaskOps::Add);
    const uint64_t created = room.SettleFrom(plain);
    Stroke(*room.ana.client, room.mask, kBlack, Vec2(60, 60), Vec2(500, 330));
    assert(WaitUntil([&]() { return room.ana.rejections == 2 && room.Is(created); }));
}

void TestLateJoin() {
    std::cout << "[entrada tardia] quem entra depois recebe a máscara, desligada, e consegue editá-la\n";
    Room room;
    const uint64_t plain = HashRoom(*room.doc);
    EditMask(*room.ana.client, room.layer, &LayerMaskOps::Add);
    Stroke(*room.ana.client, room.mask, kBlack, Vec2(60, 60), Vec2(500, 330));
    EditMask(*room.ana.client, room.layer, &LayerMaskOps::Deactivate);
    assert(WaitUntil([&]() { return room.HostLayer().HasMask() && !room.HostLayer().IsMaskActive() && room.Same(); }));
    assert(HashRoom(*room.doc) != plain);
    Guest caio;
    caio.Join(room.host.ServerPort(), "Caio");
    assert(HashRoom(*caio.client->Document()) == HashRoom(*room.doc));
    DrawTest::PumpEventsFor(50);   // as versões dos ladrilhos chegam logo depois do documento
    const uint64_t before = HashRoom(*room.doc);
    EditMask(*caio.client, room.layer, &LayerMaskOps::Invert);
    (void)room.SettleFrom(before);
    assert(caio.rejections == 0 && HashRoom(*caio.client->Document()) == HashRoom(*room.doc));
}

void TestDuplicateAndMerge() {
    std::cout << "[estrutura] duplicar leva a máscara; mesclar une a de baixo em todos\n";
    Room room;
    const uint64_t plain = HashRoom(*room.doc);
    EditMask(room.host, room.layer, &LayerMaskOps::Add);
    const uint64_t created = room.SettleFrom(plain);
    Stroke(room.host, room.mask, kBlack, Vec2(60, 60), Vec2(500, 330));
    (void)room.SettleFrom(created);

    room.ana.client->RequestDuplicate(room.layer);
    assert(WaitUntil([&]() { return room.doc->LayerCount() == 2 && room.Same(); }));
    const int32_t copy = room.doc->GetLayer(1)->Id();
    assert(LayerOf(*room.bia.client, copy).HasMask());
    assert(ComputePlaneCrc32(LayerOf(*room.bia.client, copy), MaskPlaneOf(copy)) ==
           ComputePlaneCrc32(room.HostLayer(), room.mask));

    // A de cima fica só num canto: a de baixo também muda onde só a máscara dela mexia.
    EditMask(room.host, copy, &LayerMaskOps::Remove);
    Layer& upper = *room.doc->FindLayerById(copy);
    OldTiles old_tiles;
    TileList tiles;
    for (const auto& [key, tile] : upper.Grid().Tiles()) {
        old_tiles.emplace(key, std::make_shared<Tile>(*tile));
        tiles.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
    }
    upper.Grid().Clear();
    upper.Grid().SetPixel(30, 30, kWhite);
    room.host.SubmitDelta(copy, tiles, old_tiles);
    assert(WaitUntil([&]() { return room.Same(); }));

    room.bia.client->RequestMergeDown(copy);
    assert(WaitUntil([&]() { return room.doc->LayerCount() == 1 && room.Same(); }));
    assert(!room.HostLayer().HasMask() && !LayerOf(*room.ana.client, room.layer).HasMask());
}

void TestChecksumRepairs() {
    std::cout << "[conferência] máscara estragada num convidado volta sozinha\n";
    Room room(RoomMode::Free, kQuickChecksumMs);
    const uint64_t plain = HashRoom(*room.doc);
    EditMask(room.host, room.layer, &LayerMaskOps::Add);
    const uint64_t created = room.SettleFrom(plain);
    Stroke(room.host, room.mask, kBlack, Vec2(60, 60), Vec2(500, 330));
    const uint64_t good = room.SettleFrom(created);
    LayerOf(*room.ana.client, room.layer).MaskGrid().SetPixel(100, 300, kBlack);
    LayerOf(*room.bia.client, room.layer).SetMaskActive(false);
    assert(!room.Same());
    assert(WaitUntil([&]() { return room.Is(good); }));
}

// Entrada da rede: estado de máscara fora da faixa, em plano de pixels, ou delta vazio sem ele.
void TestMalformed() {
    std::cout << "[protocolo] estado de máscara incoerente é recusado\n";
    DeltaSubmitMsg delta;
    delta.client_ref = 1;
    delta.layer_id = MaskPlaneOf(3);
    delta.mask = {MaskState::None, MaskState::On};
    const auto decoded = DecodeDeltaSubmit(Encode(delta));
    assert(decoded && decoded->mask.before == MaskState::None && decoded->mask.after == MaskState::On);
    delta.mask = {};
    assert(!DecodeDeltaSubmit(Encode(delta)));   // sem ladrilho e sem mudança: não diz nada
    delta.mask = {MaskState::Unchanged, MaskState::On};
    assert(!DecodeDeltaSubmit(Encode(delta)));
    delta.mask = {MaskState::On, static_cast<MaskState>(kMaxMaskState + 1)};
    assert(!DecodeDeltaSubmit(Encode(delta)));
    delta.mask = {MaskState::None, MaskState::On};
    delta.layer_id = 3;
    assert(!DecodeDeltaSubmit(Encode(delta)));

    CommitMsg commit;
    commit.seq = 1;
    commit.layer_id = MaskPlaneOf(3);
    commit.mask_state = MaskState::Off;
    assert(DecodeCommit(Encode(commit)) && DecodeCommit(Encode(commit))->mask_state == MaskState::Off);
    commit.layer_id = 3;
    assert(!DecodeCommit(Encode(commit)));
    assert(!IsMaskPlane(-1) && LayerOfPlane(-1) == -1 && LayerOfPlane(MaskPlaneOf(7)) == 7);
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    TestMalformed();
    TestLifecycle(/*by_host=*/false);
    TestLifecycle(/*by_host=*/true);
    TestLifecycle(/*by_host=*/false, MaskOwner::Folder);
    TestLifecycle(/*by_host=*/true, MaskOwner::Folder);
    TestLifecycle(/*by_host=*/false, MaskOwner::Linework);
    TestLifecycle(/*by_host=*/true, MaskOwner::Linework);
    TestApplyAndRemove(/*by_host=*/false);
    TestApplyAndRemove(/*by_host=*/true);
    TestSimultaneous();
    TestRemoveLosesToNewPaint();
    TestRemovedUnderStroke();
    TestPermission();
    TestLateJoin();
    TestDuplicateAndMerge();
    TestChecksumRepairs();
    std::cout << "CoopMask: todos os testes passaram." << std::endl;
    return 0;
}
