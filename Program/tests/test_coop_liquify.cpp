// F22d — liquify numa sala do Draw Coop, com anfitrião e convidado de verdade (TCP em 127.0.0.1).
// A sessão de liquify roda no documento de quem deforma e, ao aplicar, as camadas mudadas vão como
// deltas do mesmo gesto: os dois lados chegam aos mesmos pixels, um desfazer na sala volta o gesto
// inteiro, e o que a sala escreve no meio de um gesto (a confirmação do gesto anterior, a tinta de
// outro participante) não se perde nem estraga a prévia.

#include "canvas_pixel_hash.hpp"
#include "core/canvas/canvas.hpp"
#include "core/history/history_manager.hpp"
#include "core/liquify/liquify_session.hpp"
#include "event_wait.hpp"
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
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 12000;
constexpr char kPassword[] = "tinta";
constexpr int kWidth = 600;
constexpr int kHeight = 500;
constexpr int kBlockX0 = 120;
constexpr int kBlockY0 = 90;
constexpr int kBlockX1 = 420;
constexpr int kBlockY1 = 380;
constexpr int kStripePeriod = 16;
constexpr int kStripeAlpha = 90;
constexpr int kPaintSize = 40;
const Vec2 kFirstFrom(200, 200);
const Vec2 kFirstTo(290, 240);
const Vec2 kSecondFrom(300, 150);
const Vec2 kSecondTo(240, 300);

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

void PaintBlock(Layer& layer, int seed) {
    for (int y = kBlockY0; y < kBlockY1; ++y) {
        for (int x = kBlockX0; x < kBlockX1; ++x) {
            const uint8_t alpha = ((x / kStripePeriod) % 2 == 0) ? 255 : static_cast<uint8_t>(kStripeAlpha);
            layer.Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(x * 7 + seed), static_cast<uint8_t>(y * 5),
                                                static_cast<uint8_t>(x + y + seed), alpha));
        }
    }
}

// Documento de duas camadas pintadas. Montado sempre igual: a referência sem rede tem os mesmos ids.
std::shared_ptr<Canvas> BuildDocument() {
    auto doc = std::make_shared<Canvas>(kWidth, kHeight, 300.0);
    doc->AddLayer("B", LayerType::Raster);
    PaintBlock(*doc->GetLayer(0), 0);
    PaintBlock(*doc->GetLayer(1), 91);
    return doc;
}

LiquifyBrush Brush() {
    LiquifyBrush brush;
    brush.size_px = 140;
    brush.strength = 1;
    return brush;
}

// O que o canvas faz ao aplicar (CanvasWidget::CoopSubmitTiles): um delta por camada, no mesmo gesto.
void Submit(CoopSession& session, const std::vector<LiquifyLayerChange>& changes) {
    bool joined = false;
    const auto send = [&](int32_t plane, const OldTiles& old_tiles) {
        if (old_tiles.empty()) {
            return;
        }
        TileList coords;
        for (const auto& [key, tile] : old_tiles) {
            coords.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        }
        session.SubmitDelta(plane, coords, old_tiles, joined);
        joined = true;
    };
    for (const LiquifyLayerChange& change : changes) {
        send(change.layer_id, change.old_tiles);
        send(MaskPlaneOf(change.layer_id), change.old_mask_tiles);
    }
}

// Um gesto inteiro de liquify em `ids`, aplicado no documento. Na sala a umidade fica de fora.
std::vector<LiquifyLayerChange> LiquifyOnce(Canvas& doc, const std::vector<int>& ids, Vec2 from, Vec2 to) {
    HistoryManager history;
    LiquifySession session;
    const bool opened = session.Begin(doc, ids, /*with_wet=*/false);
    assert(opened);
    session.Press(doc, Brush(), from, 1);
    session.Move(doc, Brush(), (from + to) / 2, 1);
    session.Move(doc, Brush(), to, 1);
    session.Release();
    std::vector<LiquifyLayerChange> changes;
    session.Apply(doc, history, &changes);
    return changes;
}

// Tinta de outro participante no ladrilho (0, 0) da camada, mandada como delta.
void PaintDelta(CoopSession& session, int32_t layer_id) {
    Layer* layer = session.Document()->FindLayerById(layer_id);
    assert(layer);
    const Tile* orig = layer->Grid().GetTile(0, 0);
    OldTiles old_tiles;
    old_tiles[SparseGrid::MakeKey(0, 0)] = orig ? std::make_shared<Tile>(*orig) : nullptr;
    for (int y = 0; y < kPaintSize; ++y) {
        for (int x = 0; x < kPaintSize; ++x) {
            layer->Grid().SetPixel(210 + x, 190 + y, Color32(250, 250, 20, 255));
        }
    }
    session.SubmitDelta(layer_id, {{0, 0}}, old_tiles, false);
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
    std::shared_ptr<Canvas> doc = BuildDocument();
    CoopHost host;
    Guest ana;
    int32_t a = 0;
    int32_t b = 0;
    Room() {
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
        const bool started = host.Start(cfg, error);
        assert(started);
        ana.Join(host.ServerPort(), "Ana");
    }
    [[nodiscard]] Canvas& GuestDoc() const { return *ana.client->Document(); }
    [[nodiscard]] bool Same() const { return Hash(GuestDoc()) == Hash(*doc); }
    [[nodiscard]] bool Is(uint64_t h) const { return Hash(*doc) == h && Same(); }
};

void TestGuestGesture() {
    std::cout << "[convidado] gesto em duas camadas: mesmos pixels nos dois lados, um desfazer para as duas\n";
    Room room;
    const uint64_t before = Hash(*room.doc);
    auto reference = BuildDocument();
    LiquifyOnce(*reference, {room.a, room.b}, kFirstFrom, kFirstTo);

    const auto changes = LiquifyOnce(room.GuestDoc(), {room.a, room.b}, kFirstFrom, kFirstTo);
    assert(changes.size() == 2);
    Submit(*room.ana.client, changes);
    assert(WaitUntil([&]() { return room.Is(Hash(*reference)); }));
    assert(Hash(*reference) != before);
    assert(WaitUntil([&]() { return room.ana.client->CanUndoInSession(); }));

    room.ana.client->RequestUndo();
    assert(WaitUntil([&]() { return room.Is(before); }));
    assert(!room.ana.client->CanUndoInSession());   // as duas camadas saíram no mesmo passo
    assert(WaitUntil([&]() { return room.ana.client->CanRedoInSession(); }));
    room.ana.client->RequestRedo();
    assert(WaitUntil([&]() { return room.Is(Hash(*reference)); }));
    room.host.Leave();
}

void TestNextGestureBeforeConfirmation() {
    std::cout << "[convidado] segundo gesto começa antes de o primeiro ser confirmado: a prévia sobrevive\n";
    Room room;
    auto reference = BuildDocument();
    LiquifyOnce(*reference, {room.a, room.b}, kFirstFrom, kFirstTo);
    LiquifyOnce(*reference, {room.a, room.b}, kSecondFrom, kSecondTo);

    Canvas& doc = room.GuestDoc();
    Submit(*room.ana.client, LiquifyOnce(doc, {room.a, room.b}, kFirstFrom, kFirstTo));

    // Segundo gesto pela metade, ainda sem resposta da sala.
    HistoryManager history;
    LiquifySession session;
    const bool opened = session.Begin(doc, {room.a, room.b}, /*with_wet=*/false);
    assert(opened);
    session.Press(doc, Brush(), kSecondFrom, 1);
    session.Move(doc, Brush(), (kSecondFrom + kSecondTo) / 2, 1);
    const uint64_t preview = Hash(doc);

    int commits = 0;
    int redrawn = 0;
    QObject::connect(room.ana.client.get(), &CoopSession::tilesChanged,
                     [&](int layer_id, const TileList& tiles) {
                         ++commits;
                         redrawn += session.Rebase(doc, layer_id, tiles).IsEmpty() ? 0 : 1;
                     });
    assert(WaitUntil([&]() { return commits >= 2; }));   // as duas camadas do primeiro gesto
    assert(redrawn == 0);            // a confirmação não traz pixels: a prévia nem é tocada
    assert(Hash(doc) == preview);

    session.Move(doc, Brush(), kSecondTo, 1);
    session.Release();
    std::vector<LiquifyLayerChange> changes;
    session.Apply(doc, history, &changes);
    Submit(*room.ana.client, changes);
    assert(WaitUntil([&]() { return room.Is(Hash(*reference)); }));
    room.host.Leave();
}

void TestForeignPaintDuringGesture() {
    std::cout << "[convidado] o anfitrião pinta na camada no meio do gesto: a tinta dele não se perde\n";
    Room room;
    // Referência: a tinta do anfitrião já estava lá antes do gesto.
    auto reference = BuildDocument();
    for (int y = 0; y < kPaintSize; ++y) {
        for (int x = 0; x < kPaintSize; ++x) {
            reference->GetLayer(0)->Grid().SetPixel(210 + x, 190 + y, Color32(250, 250, 20, 255));
        }
    }
    LiquifyOnce(*reference, {room.a}, kFirstFrom, kFirstTo);

    Canvas& doc = room.GuestDoc();
    HistoryManager history;
    LiquifySession session;
    const bool opened = session.Begin(doc, {room.a}, /*with_wet=*/false);
    assert(opened);
    session.Press(doc, Brush(), kFirstFrom, 1);
    session.Move(doc, Brush(), (kFirstFrom + kFirstTo) / 2, 1);

    int redrawn = 0;
    QObject::connect(room.ana.client.get(), &CoopSession::tilesChanged,
                     [&](int layer_id, const TileList& tiles) {
                         redrawn += session.Rebase(doc, layer_id, tiles).IsEmpty() ? 0 : 1;
                     });
    PaintDelta(room.host, room.a);
    assert(WaitUntil([&]() { return redrawn >= 1; }));

    session.Move(doc, Brush(), kFirstTo, 1);
    session.Release();
    std::vector<LiquifyLayerChange> changes;
    session.Apply(doc, history, &changes);
    Submit(*room.ana.client, changes);
    assert(WaitUntil([&]() { return room.Is(Hash(*reference)); }));
    room.host.Leave();
}

void TestHostGesture() {
    std::cout << "[anfitriao] o mesmo gesto feito pelo anfitrião chega ao convidado e desfaz inteiro\n";
    Room room;
    const uint64_t before = Hash(*room.doc);
    auto reference = BuildDocument();
    LiquifyOnce(*reference, {room.a, room.b}, kFirstFrom, kFirstTo);

    Submit(room.host, LiquifyOnce(*room.doc, {room.a, room.b}, kFirstFrom, kFirstTo));
    assert(WaitUntil([&]() { return room.Is(Hash(*reference)); }));
    assert(room.host.CanUndoInSession());
    room.host.RequestUndo();
    assert(WaitUntil([&]() { return room.Is(before); }));
    assert(!room.host.CanUndoInSession());
    room.host.Leave();
}

uint32_t MaskCrc(const Canvas& doc, int32_t id) {
    return ComputePlaneCrc32(*doc.FindLayerById(id), MaskPlaneOf(id));
}

// F25: a máscara deforma junto e viaja no mesmo gesto; o que outro pinta nela no meio não se perde.
void TestMaskFollows() {
    std::cout << "[máscara] deforma junto nos dois lados e volta no mesmo desfazer\n";
    Room room;
    const auto hide_block = [](Layer& layer) {
        ApplyMaskState(layer, MaskState::On);
        for (int y = kBlockY0; y < kBlockY1; ++y) {
            for (int x = kFirstFrom.x; x < kBlockX1; ++x) {
                layer.MaskGrid().SetPixel(x, y, Color32(0, 0, 0, 255));
            }
        }
    };
    const auto hide_corner = [](Layer& layer) {
        for (int y = 0; y < kPaintSize; ++y) {
            for (int x = 0; x < kPaintSize; ++x) {
                layer.MaskGrid().SetPixel(150 + x, 180 + y, Color32(0, 0, 0, 255));
            }
        }
    };
    auto reference = BuildDocument();
    hide_block(*reference->FindLayerById(room.a));
    hide_block(*room.doc->FindLayerById(room.a));
    hide_block(*room.GuestDoc().FindLayerById(room.a));
    const uint32_t before = MaskCrc(*room.doc, room.a);
    const uint64_t pixels = Hash(*room.doc);
    hide_corner(*reference->FindLayerById(room.a));
    const uint32_t painted = MaskCrc(*reference, room.a);
    LiquifyOnce(*reference, {room.a}, kFirstFrom, kFirstTo);
    const uint32_t warped = MaskCrc(*reference, room.a);
    assert(warped != before && warped != painted);

    Canvas& doc = room.GuestDoc();
    HistoryManager history;
    LiquifySession session;
    const bool opened = session.Begin(doc, {room.a}, /*with_wet=*/false);
    assert(opened);
    session.Press(doc, Brush(), kFirstFrom, 1);
    session.Move(doc, Brush(), (kFirstFrom + kFirstTo) / 2, 1);
    int redrawn = 0;
    QObject::connect(room.ana.client.get(), &CoopSession::tilesChanged, [&](int plane, const TileList& tiles) {
        redrawn += session.Rebase(doc, LayerOfPlane(plane), tiles).IsEmpty() ? 0 : 1;
    });
    Layer& host_layer = *room.doc->FindLayerById(room.a);
    OldTiles old_tiles;
    old_tiles[SparseGrid::MakeKey(0, 0)] = std::make_shared<Tile>(*host_layer.MaskGrid().GetTile(0, 0));
    hide_corner(host_layer);
    room.host.SubmitDelta(MaskPlaneOf(room.a), {{0, 0}}, old_tiles);
    assert(WaitUntil([&]() { return redrawn >= 1; }));

    session.Move(doc, Brush(), kFirstTo, 1);
    session.Release();
    std::vector<LiquifyLayerChange> changes;
    session.Apply(doc, history, &changes);
    assert(changes.size() == 1 && !changes[0].old_mask_tiles.empty());
    Submit(*room.ana.client, changes);
    assert(WaitUntil([&]() {
        return room.Is(Hash(*reference)) && MaskCrc(*room.doc, room.a) == warped && MaskCrc(doc, room.a) == warped;
    }));
    assert(WaitUntil([&]() { return room.ana.client->CanUndoInSession(); }));
    room.ana.client->RequestUndo();
    assert(WaitUntil([&]() {
        return room.Is(pixels) && MaskCrc(*room.doc, room.a) == painted && MaskCrc(doc, room.a) == painted;
    }));
    assert(!room.ana.client->CanUndoInSession());
    room.host.Leave();
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    TestGuestGesture();
    TestNextGestureBeforeConfirmation();
    TestForeignPaintDuringGesture();
    TestHostGesture();
    TestMaskFollows();
    std::cout << "CoopLiquify OK\n";
    return 0;
}
