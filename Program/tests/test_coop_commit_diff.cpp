// Draw Coop, protocolo 9 — o commit de um traço manda só a diferença de cada ladrilho quando todos
// os participantes têm o mesmo conteúdo de antes. Com anfitrião e convidados de verdade (TCP em
// 127.0.0.1), sobre uma camada já pintada:
//  - traço de convidado e de anfitrião: todos terminam iguais ao traço feito sem rede, os ladrilhos
//    vão como diferença e pesam muito menos que inteiros, e ninguém precisa pedir a camada de novo;
//  - dois traços seguidos do mesmo convidado, sem esperar a sala;
//  - dois convidados riscando o mesmo ladrilho ao mesmo tempo: o anfitrião manda inteiro e ninguém
//    pede a camada de novo;
//  - quem entra na sala com um traço pela metade recebe esse traço inteiro;
//  - se o ladrilho de alguém não é o do anfitrião, a diferença não fecha, ele pede a camada de novo
//    e termina igual.
//  - balde, mover e filtro (protocolo 18), de convidado e de anfitrião: a menor das duas formas, nos dois
//    sentidos; e vai inteiro quando a base é duvidosa (dois seguidos, desfazer a caminho, retrato velho, traço
//    de outro por cima). Base errada que escapa disso é recusada e o convidado recebe o ladrilho certo.
// E, sem rede: a diferença vai e volta, a troca grande vai inteira, e a mensagem guarda o CRC.

#include "brush/brush_engine.hpp"
#include "canvas_pixel_hash.hpp"
#include "core/canvas/canvas.hpp"
#include "event_wait.hpp"
#include "net/coop_client.hpp"
#include "net/coop_edit_messages.hpp"
#include "net/coop_host.hpp"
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
constexpr int kStrokePoints = 30;
constexpr double kStrokeStepMs = 16;
constexpr uint32_t kNoiseMul = 2654435761u;
constexpr int kNoiseShift = 13;
constexpr int kScribbleSize = 20;
constexpr size_t kMinGain = 5;   // a diferença precisa pesar pelo menos 5 vezes menos que inteiro
const Color32 kInk(20, 20, 20, 255);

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

// Cor de cada pixel sem relação com a do vizinho: um ladrilho assim quase não compacta, como uma
// pintura cheia de textura.
Color32 Noise(int x, int y) {
    uint32_t h = (static_cast<uint32_t>(x) * kNoiseMul) ^ (static_cast<uint32_t>(y) * (kNoiseMul >> 1));
    h ^= h >> kNoiseShift;
    h *= kNoiseMul;
    return Color32(static_cast<uint8_t>(h), static_cast<uint8_t>(h >> 8), static_cast<uint8_t>(h >> 16), 255);
}

std::shared_ptr<Canvas> BuildDocument() {
    auto doc = std::make_shared<Canvas>(kWidth, kHeight, 300.0);
    Layer& layer = *doc->GetLayer(0);
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            layer.Grid().SetPixel(x, y, Noise(x, y));
        }
    }
    return doc;
}

BrushParams Pen() {
    BrushParams p;
    p.size = 12;
    p.hardness = 0.8;
    p.spacing = 0.1;
    p.stabilizer = StabilizerLevel::Off;
    return p;
}

std::vector<StrokePoint> Line(Vec2 from, Vec2 to) {
    std::vector<StrokePoint> pts;
    for (int i = 0; i < kStrokePoints; ++i) {
        const double t = static_cast<double>(i) / (kStrokePoints - 1);
        pts.emplace_back(from + (to - from) * t, 0.8, 0.0, 0.0, i * kStrokeStepMs);
    }
    return pts;
}

// O traço como a tela o faz: prévia no documento da sessão e os mesmos pontos para a sala. Pode
// ser feito em partes (Advance) para dois traços andarem ao mesmo tempo.
struct LiveStroke {
    CoopSession* session = nullptr;
    int32_t layer_id = 0;
    std::vector<StrokePoint> pts;
    BrushEngine engine;
    uint32_t ref = 0;
    size_t next = 1;

    LiveStroke(CoopSession& s, int32_t layer, std::vector<StrokePoint> points)
        : session(&s), layer_id(layer), pts(std::move(points)) {
        engine.SetParams(Pen());
        engine.SetActiveColor(kInk);
        engine.SetStabilizerLevel(0);
        engine.SetTargetLayerId(layer_id);
        engine.BeginStroke(*session->Document(), pts.front());
        ref = session->BeginLocalStroke(layer_id, Pen(), kInk, pts.front());
        session->TrackLocalStroke(ref, layer_id, &engine.StrokeOldTiles());
    }

    void Advance(size_t until) {
        for (; next < until && next < pts.size(); ++next) {
            engine.UpdateStroke(*session->Document(), pts[next]);
            session->AddLocalPoint(ref, pts[next]);
        }
    }

    void Finish() {
        Advance(pts.size());
        engine.EndStroke(*session->Document());
        session->EndLocalStroke(ref, layer_id, engine.StrokeOldTiles());
    }
};

void Paint(CoopSession& session, int32_t layer_id, const std::vector<StrokePoint>& pts) {
    LiveStroke stroke(session, layer_id, pts);
    stroke.Finish();
}

void PaintOffline(Canvas& doc, const std::vector<StrokePoint>& pts) {
    BrushEngine engine;
    engine.SetParams(Pen());
    engine.SetActiveColor(kInk);
    engine.SetStabilizerLevel(0);
    engine.SetTargetLayerId(doc.GetLayer(0)->Id());
    engine.BeginStroke(doc, pts.front());
    for (size_t i = 1; i < pts.size(); ++i) {
        engine.UpdateStroke(doc, pts[i]);
    }
    engine.EndStroke(doc);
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
    std::shared_ptr<Canvas> doc = BuildDocument();
    CoopHost host;
    Guest ana;
    Guest bia;
    int32_t layer = 0;
    Room() {
        layer = doc->GetLayer(0)->Id();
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
        bia.Join(host.ServerPort(), "Bia");
    }
    [[nodiscard]] bool AllAre(uint64_t h) const {
        return Hash(*doc) == h && Hash(ana.Doc()) == h && Hash(bia.Doc()) == h;
    }
    [[nodiscard]] size_t Resyncs() const {
        return ana.client->DiffResyncRequests() + bia.client->DiffResyncRequests();
    }
};

// Quanto pesariam, inteiros, os ladrilhos que diferem entre os dois documentos.
size_t FullBytesOfChangedTiles(const Canvas& before, const Canvas& after) {
    size_t bytes = 0;
    for (const auto& [key, tile] : after.GetLayer(0)->Grid().Tiles()) {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        const Tile* was = before.GetLayer(0)->Grid().GetTile(tx, ty);
        if (was && TileCrc32(*was) == TileCrc32(*tile)) {
            continue;
        }
        TileEncoding encoding = TileEncoding::Empty;
        Bytes data;
        EncodeTilePayload(tile.get(), encoding, data);
        bytes += data.size();
    }
    return bytes;
}

void TestStrokesGoAsDiff() {
    std::cout << "[traco] convidado e anfitrião sobre pintura: iguais ao traço sem rede, só a diferença vai\n";
    const auto first = Line(Vec2(60, 80), Vec2(420, 330));
    const auto second = Line(Vec2(500, 60), Vec2(120, 420));
    auto reference = BuildDocument();
    const auto untouched = BuildDocument();
    PaintOffline(*reference, first);
    const uint64_t after_first = Hash(*reference);
    const size_t full_bytes = FullBytesOfChangedTiles(*untouched, *reference);
    PaintOffline(*reference, second);

    Room room;
    Paint(*room.ana.client, room.layer, first);
    assert(WaitUntil([&]() { return room.ana.client->CanUndoInSession() && room.AllAre(after_first); }));
    const CoopHost::CommitTileCounters guest_stroke = room.host.CommitCounters();
    std::cout << "  caneta de 12 px: " << guest_stroke.diff_tiles << " ladrilhos como diferenca, "
              << guest_stroke.full_tiles << " inteiros, " << guest_stroke.pixel_bytes << " B (inteiros seriam "
              << full_bytes << " B)\n";
    assert(guest_stroke.diff_tiles > 0 && guest_stroke.full_tiles == 0);
    assert(guest_stroke.pixel_bytes * kMinGain < full_bytes);

    Paint(room.host, room.layer, second);
    assert(WaitUntil([&]() { return room.AllAre(Hash(*reference)); }));
    assert(room.host.CommitCounters().diff_tiles > guest_stroke.diff_tiles);
    assert(room.host.CommitCounters().full_tiles == 0);

    // Desfazer: todos voltam.
    room.host.RequestUndo();
    assert(WaitUntil([&]() { return room.AllAre(after_first); }));
    assert(room.Resyncs() == 0);
    room.host.Leave();
}

void TestTwoStrokesInARow() {
    std::cout << "[traco] dois traços seguidos no mesmo ladrilho, sem esperar a sala\n";
    const auto first = Line(Vec2(40, 40), Vec2(200, 180));
    const auto second = Line(Vec2(200, 40), Vec2(40, 180));
    auto reference = BuildDocument();
    PaintOffline(*reference, first);
    PaintOffline(*reference, second);

    Room room;
    Paint(*room.ana.client, room.layer, first);
    Paint(*room.ana.client, room.layer, second);
    assert(Hash(room.ana.Doc()) == Hash(*reference));
    assert(WaitUntil([&]() { return room.AllAre(Hash(*reference)); }));
    assert(room.host.CommitCounters().diff_tiles >= 2 && room.Resyncs() == 0);
    room.host.Leave();
}

void TestTwoGuestsOnTheSameTile() {
    std::cout << "[traco] dois convidados no mesmo ladrilho ao mesmo tempo: vai inteiro, ninguém pede de novo\n";
    Room room;
    LiveStroke ana(*room.ana.client, room.layer, Line(Vec2(30, 30), Vec2(220, 200)));
    LiveStroke bia(*room.bia.client, room.layer, Line(Vec2(220, 30), Vec2(30, 200)));
    for (size_t step = kStrokePoints / 3; step <= kStrokePoints; step += kStrokePoints / 3) {
        ana.Advance(step);
        bia.Advance(step);
        DrawTest::PumpEventsFor(40);   // o anfitrião pinta os dois pela metade
    }
    ana.Finish();
    DrawTest::PumpEventsFor(40);
    bia.Finish();
    assert(WaitUntil([&]() {
        return room.ana.client->CanUndoInSession() && room.bia.client->CanUndoInSession() &&
               room.AllAre(Hash(*room.doc));
    }));
    assert(room.host.CommitCounters().full_tiles > 0);
    assert(room.Resyncs() == 0);
    room.host.Leave();
}

void TestJoinDuringStroke() {
    std::cout << "[entrada] quem entra com um traço pela metade recebe esse traço inteiro\n";
    Room room;
    LiveStroke ana(*room.ana.client, room.layer, Line(Vec2(60, 60), Vec2(380, 300)));
    ana.Advance(kStrokePoints / 2);
    DrawTest::PumpEventsFor(60);   // o anfitrião já pintou a metade
    Guest cleo;
    cleo.Join(room.host.ServerPort(), "Cleo");
    ana.Finish();
    assert(WaitUntil([&]() {
        return room.ana.client->CanUndoInSession() && room.AllAre(Hash(*room.doc)) &&
               Hash(cleo.Doc()) == Hash(*room.doc);
    }));
    assert(room.host.CommitCounters().diff_tiles == 0);
    assert(room.Resyncs() == 0 && cleo.client->DiffResyncRequests() == 0);
    room.host.Leave();
}

void TestWrongBaseAsksForTheLayer() {
    std::cout << "[conferencia] ladrilho diferente do anfitrião: a diferença não fecha e a camada vem de novo\n";
    Room room;
    // O ladrilho da Bia deixa de ser o da sala sem a sala saber (o que uma prévia de ferramenta faz).
    Layer* bia_layer = room.bia.Doc().FindLayerById(room.layer);
    for (int y = 0; y < kScribbleSize; ++y) {
        for (int x = 0; x < kScribbleSize; ++x) {
            bia_layer->Grid().SetPixel(100 + x, 100 + y, Color32(255, 0, 255, 255));
        }
    }
    assert(Hash(room.bia.Doc()) != Hash(*room.doc));

    Paint(room.host, room.layer, Line(Vec2(40, 40), Vec2(210, 190)));
    assert(WaitUntil([&]() { return room.AllAre(Hash(*room.doc)); }));
    assert(room.bia.client->DiffResyncRequests() == 1);
    assert(room.ana.client->DiffResyncRequests() == 0);
    room.host.Leave();
}

// --- Edições que não são traço (protocolo 18) ---

constexpr int kPatch = 40;   // lado do quadrado que o "balde" pinta
const Color32 kPatchColor(200, 30, 90, 255);

void FillPatch(Canvas& doc, int32_t layer_id, int left, int top, Color32 color) {
    Layer& layer = *doc.FindLayerById(layer_id);
    for (int y = top; y < top + kPatch; ++y) {
        for (int x = left; x < left + kPatch; ++x) {
            layer.Grid().SetPixel(x, y, color);
        }
    }
}

OldTiles Shot(const Canvas& doc, int32_t layer_id, const TileList& tiles) {
    OldTiles old_tiles;
    for (const auto& [tx, ty] : tiles) {
        old_tiles[SparseGrid::MakeKey(tx, ty)] =
            std::make_shared<Tile>(*doc.FindLayerById(layer_id)->Grid().GetTile(tx, ty));
    }
    return old_tiles;
}

// Um balde no ladrilho (0, 0), como a tela manda: pinta aqui e envia com o retrato de antes.
void Bucket(CoopSession& session, int32_t layer_id, int left, int top, Color32 color = kPatchColor) {
    const TileList tiles = {{0, 0}};
    const OldTiles old_tiles = Shot(*session.Document(), layer_id, tiles);
    FillPatch(*session.Document(), layer_id, left, top, color);
    session.SubmitDelta(layer_id, tiles, old_tiles);
}

size_t WholeTileBytes(const Canvas& doc, int32_t layer_id) {
    TileEncoding encoding = TileEncoding::Empty;
    Bytes data;
    EncodeTilePayload(doc.FindLayerById(layer_id)->Grid().GetTile(0, 0), encoding, data);
    return data.size();
}

bool Settled(const Room& room, const Canvas& expected) {
    return room.ana.client->CanUndoInSession() && room.AllAre(Hash(expected));
}

void TestBucketGoesAsDiff() {
    std::cout << "[balde] convidado e anfitrião: só a diferença, nos dois sentidos; desfazer também\n";
    const auto untouched = BuildDocument();
    auto reference = BuildDocument();
    Room room;
    const size_t whole = WholeTileBytes(*room.doc, room.layer);
    FillPatch(*reference, room.layer, 10, 10, kPatchColor);
    Bucket(*room.ana.client, room.layer, 10, 10);
    assert(WaitUntil([&]() { return Settled(room, *reference); }));
    const CoopClient::DeltaCounters sent = room.ana.client->SentDeltas();
    const CoopHost::CommitTileCounters spread = room.host.CommitCounters();
    std::cout << "  ladrilho inteiro " << whole << " B; convidado mandou " << sent.pixel_bytes
              << " B, anfitrião repassou " << spread.pixel_bytes << " B\n";
    assert(sent.diff_tiles == 1 && sent.full_tiles == 0 && sent.pixel_bytes * kMinGain < whole);
    assert(spread.diff_tiles == 1 && spread.full_tiles == 0 && spread.pixel_bytes * kMinGain < whole);

    const bool asked = room.ana.client->RequestUndo();
    assert(asked && WaitUntil([&]() { return room.AllAre(Hash(*untouched)); }));
    FillPatch(*untouched, room.layer, 90, 90, kPatchColor);
    Bucket(room.host, room.layer, 90, 90);
    assert(WaitUntil([&]() { return room.AllAre(Hash(*untouched)); }));
    assert(room.host.CommitCounters().full_tiles == 0 && room.Resyncs() == 0);
    room.host.Leave();
}

void TestWholeWhenSmaller() {
    std::cout << "[mover] o que muda o ladrilho todo vai da forma menor, mesmo mudando menos da metade dos bytes\n";
    Tile before;
    Tile after;
    for (int y = 0; y < Tile::SIZE; ++y) {
        for (int x = 0; x < Tile::SIZE / 4; ++x) {   // um desenho de ruído que anda para o lado
            const auto at = static_cast<size_t>(y) * Tile::SIZE + static_cast<size_t>(x);
            before.Data()[at] = Noise(x, y);
            after.Data()[at + Tile::SIZE / 2] = Noise(x, y);
        }
    }
    CommitTileMsg stroke_rule;
    EncodeCommitPixels(&after, &before, stroke_rule);
    TileEncoding encoding = TileEncoding::Empty;
    Bytes data;
    uint32_t crc = 0;
    EncodeSmallestPixels(&after, &before, encoding, data, crc);
    assert(stroke_rule.encoding == TileEncoding::ZlibXor);
    assert(encoding == TileEncoding::Zlib && crc == 0 && data.size() < stroke_rule.data.size());
}

void TestDoubtfulBaseGoesWhole() {
    std::cout << "[balde] base duvidosa vai inteira e é aceita: dois seguidos, desfazer a caminho, retrato velho\n";
    Room room;
    auto reference = BuildDocument();
    FillPatch(*reference, room.layer, 10, 10, kPatchColor);
    FillPatch(*reference, room.layer, 30, 30, kInk);
    Bucket(*room.ana.client, room.layer, 10, 10);
    Bucket(*room.ana.client, room.layer, 30, 30, kInk);
    assert(WaitUntil([&]() { return Settled(room, *reference); }));
    assert(room.ana.client->SentDeltas().full_tiles == 1);

    const bool asked = room.ana.client->RequestUndo();
    Bucket(*room.ana.client, room.layer, 120, 120);
    assert(asked && room.ana.client->SentDeltas().full_tiles == 2);
    assert(WaitUntil([&]() { return room.ana.client->CanUndoInSession() && room.AllAre(Hash(*room.doc)); }));

    // A ferramenta da Ana começou antes de o balde da Bia chegar.
    const TileList tiles = {{0, 0}};
    const OldTiles stale = Shot(room.ana.Doc(), room.layer, tiles);
    Bucket(*room.bia.client, room.layer, 180, 10, kInk);
    assert(WaitUntil([&]() { return room.bia.client->CanUndoInSession() && room.AllAre(Hash(*room.doc)); }));
    int refused = 0;
    QObject::connect(room.ana.client.get(), &CoopSession::editRejected, [&]() { ++refused; });
    FillPatch(room.ana.Doc(), room.layer, 180, 180, kPatchColor);
    const uint64_t expected = Hash(room.ana.Doc());
    room.ana.client->SubmitDelta(room.layer, tiles, stale);
    assert(room.ana.client->SentDeltas().full_tiles == 3);
    assert(WaitUntil([&]() { return room.AllAre(expected); }));
    assert(refused == 0 && room.Resyncs() == 0);
    room.host.Leave();
}

void TestBucketUnderOpenStroke() {
    std::cout << "[balde] no ladrilho em que outro está no meio de um traço: aceito, e todos terminam iguais\n";
    Room room;
    int refused = 0;
    QObject::connect(room.ana.client.get(), &CoopSession::editRejected, [&]() { ++refused; });
    LiveStroke bia(*room.bia.client, room.layer, Line(Vec2(30, 30), Vec2(220, 200)));
    bia.Advance(kStrokePoints / 2);
    DrawTest::PumpEventsFor(60);   // o anfitrião já tem a metade do traço no documento dele
    assert(Hash(*room.doc) != Hash(room.ana.Doc()));
    Bucket(*room.ana.client, room.layer, 200, 10);
    assert(room.ana.client->SentDeltas().diff_tiles == 1);
    assert(WaitUntil([&]() { return room.ana.client->CanUndoInSession() || refused > 0; }));
    assert(refused == 0);
    bia.Finish();
    assert(WaitUntil([&]() { return room.bia.client->CanUndoInSession() && room.AllAre(Hash(*room.doc)); }));
    assert(room.doc->FindLayerById(room.layer)->Grid().GetPixel(210, 20) == kPatchColor);
    room.host.Leave();
}

void TestWrongBaseIsRefused() {
    std::cout << "[balde] base que não é a do anfitrião: recusa sem mexer no desenho e manda o ladrilho certo\n";
    Room room;
    const uint64_t official = Hash(*room.doc);
    FillPatch(room.ana.Doc(), room.layer, 100, 100, Color32(255, 0, 255, 255));   // a sala não sabe disto
    int refused = 0;
    QObject::connect(room.ana.client.get(), &CoopSession::editRejected, [&]() { ++refused; });
    Bucket(*room.ana.client, room.layer, 10, 10);
    assert(WaitUntil([&]() { return refused == 1 && room.AllAre(official); }));
    room.host.Leave();
}

void TestEncoding() {
    std::cout << "[codificacao] a diferença vai e volta; troca grande ou sem base vai inteira\n";
    const auto doc = BuildDocument();
    Tile before = *doc->GetLayer(0)->Grid().GetTile(0, 0);
    Tile after = before;
    for (int i = 0; i < Tile::SIZE; ++i) {
        after.Data()[static_cast<size_t>(i) * Tile::SIZE + static_cast<size_t>(i)] = Color32(1, 2, 3, 255);
    }
    CommitTileMsg msg;
    EncodeCommitPixels(&after, &before, msg);
    assert(msg.encoding == TileEncoding::ZlibXor && msg.content_crc == TileCrc32(after));

    const auto back = DecodeCommitTile(Encode(msg));
    assert(back && back->encoding == TileEncoding::ZlibXor && back->content_crc == msg.content_crc);
    Tile restored;
    const bool inflated = DecodeTilePayload(TileEncoding::Zlib, back->data, restored);
    assert(inflated);
    ApplyTileDiff(restored, &before);
    assert(TileCrc32(restored) == TileCrc32(after));

    CommitTileMsg whole;
    EncodeCommitPixels(&after, nullptr, whole);   // ninguém garante a base
    assert(whole.encoding == TileEncoding::Zlib && whole.data.size() > msg.data.size() * kMinGain);

    Tile repainted = before;   // quase tudo mudou: a diferença não compensa
    for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
        repainted.Data()[i] = Color32(static_cast<uint8_t>(i), 7, static_cast<uint8_t>(i >> 8), 255);
    }
    CommitTileMsg big;
    EncodeCommitPixels(&repainted, &before, big);
    assert(big.encoding == TileEncoding::Zlib);

    CommitTileMsg erased;
    const Tile blank;
    EncodeCommitPixels(&blank, &before, erased);
    assert(erased.encoding == TileEncoding::Empty && erased.data.empty());

    CommitTileMsg bad_wet = msg;   // a umidade nunca vai como diferença
    bad_wet.wet_encoding = TileEncoding::ZlibXor;
    bad_wet.wet_data = msg.data;
    assert(!DecodeCommitTile(Encode(bad_wet)));
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    TestEncoding();
    TestStrokesGoAsDiff();
    TestTwoStrokesInARow();
    TestTwoGuestsOnTheSameTile();
    TestJoinDuringStroke();
    TestWrongBaseAsksForTheLayer();
    TestBucketGoesAsDiff();
    TestWholeWhenSmaller();
    TestDoubtfulBaseGoesWhole();
    TestBucketUnderOpenStroke();
    TestWrongBaseIsRefused();
    std::cout << "CoopCommitDiff OK\n";
    return 0;
}
