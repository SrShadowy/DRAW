// F14/C2 — edicao do Draw Coop pela REDE (loopback TCP): tracos, camadas proprias, permissoes,
// saida e entrada tardia. Criterio: Host e convidados terminam com pixels IDENTICOS.

#include "brush/brush_engine.hpp"
#include "event_wait.hpp"
#include "brush/brush_tip.hpp"
#include "core/canvas/canvas.hpp"
#include "net/coop_client.hpp"
#include "net/coop_host.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kWaitTimeoutMs = 8000;
constexpr int kTestLayerChecksumMs = 200;
constexpr int kEventSliceMs = 5;
constexpr char kPassword[] = "tinta";

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitTimeoutMs) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeout_ms) {
            return false;
        }
        DrawTest::PumpEventsFor(kEventSliceMs);
    }
    return true;
}

void FlushDeferredDeletes() {
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

uint64_t HashCanvas(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        h = (h ^ static_cast<uint64_t>(layer->Id())) * 1099511628211ULL;
        for (int32_t y = 0; y < canvas.Height(); ++y) {
            for (int32_t x = 0; x < canvas.Width(); ++x) {
                const Color32 c = layer->Grid().GetPixel(x, y);
                h = (h ^ ((uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a)) *
                    1099511628211ULL;
            }
        }
    }
    return h;
}

BrushParams Pen() {
    BrushParams p;
    p.size = 12.0;
    p.hardness = 0.8;
    p.spacing = 0.08;
    p.stabilizer = StabilizerLevel::Off;
    return p;
}

std::vector<StrokePoint> MakeStroke(double x0, double y0, double dx, double dy) {
    std::vector<StrokePoint> pts;
    for (int i = 0; i < 30; ++i) {
        pts.emplace_back(Vec2(x0 + dx * i, y0 + dy * i), 0.8, 0.0, 0.0, i * 16.0);
    }
    return pts;
}

// Pinta como a UI: previa no documento local + mesma sequencia de pontos para a sessao.
void PaintViaSessionWithParams(CoopSession& session, int32_t layer_id, const BrushParams& params,
                               const std::vector<StrokePoint>& pts, Color32 color) {
    Canvas& doc = *session.Document();
    BrushEngine engine;
    engine.SetParams(params);
    engine.SetActiveColor(color);
    engine.SetStabilizerLevel(0);
    engine.SetTargetLayerId(layer_id);
    engine.BeginStroke(doc, pts.front());
    const uint32_t ref = session.BeginLocalStroke(layer_id, params, color, pts.front());
    for (size_t i = 1; i < pts.size(); ++i) {
        engine.UpdateStroke(doc, pts[i]);
        session.AddLocalPoint(ref, pts[i]);
    }
    engine.EndStroke(doc);
    session.EndLocalStroke(ref, layer_id, engine.StrokeOldTiles());
}

void PaintViaSession(CoopSession& session, int32_t layer_id, const std::vector<StrokePoint>& pts,
                     Color32 color) {
    PaintViaSessionWithParams(session, layer_id, Pen(), pts, color);
}

struct Guest {
    std::unique_ptr<CoopClient> client = std::make_unique<CoopClient>();
    bool joined = false;
    bool ended = false;
    int commits_seen = 0;
    int rejections = 0;
    int last_selected_layer = -1;

    Guest() {
        QObject::connect(client.get(), &CoopClient::joined, [this]() { joined = true; });
        QObject::connect(client.get(), &CoopSession::ended, [this](const QString&) { ended = true; });
        QObject::connect(client.get(), &CoopSession::tilesChanged,
                         [this](int, const TileList&) { ++commits_seen; });
        QObject::connect(client.get(), &CoopSession::editRejected, [this](const QString&) { ++rejections; });
        QObject::connect(client.get(), &CoopSession::layersChanged,
                         [this](int selected) { if (selected >= 0) last_selected_layer = selected; });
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

std::shared_ptr<Canvas> MakeDocument() {
    auto doc = std::make_shared<Canvas>(700, 500, 300.0);
    for (int y = 60; y < 200; ++y) {
        for (int x = 60; x < 400; ++x) {
            doc->ActiveLayer()->Grid().SetPixel(x, y, Color32(40, 90, 210, 255));
        }
    }
    return doc;
}

bool AllEqual(CoopHost& host, std::initializer_list<Guest*> guests) {
    const uint64_t h = HashCanvas(*host.Document());
    for (Guest* g : guests) {
        if (!g->client->Document() || HashCanvas(*g->client->Document()) != h) {
            return false;
        }
    }
    return true;
}

void StartHost(CoopHost& host, RoomMode mode, const std::shared_ptr<Canvas>& doc) {
    HostConfig cfg;
    cfg.room_name = "Sala";
    cfg.nick = "Anfitriao";
    cfg.password = kPassword;
    cfg.bind_address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.mode = mode;
    cfg.document = doc;
    // O resync é provado pelo checksum periódico; o teste não precisa esperar os 5 s do produto.
    cfg.timeouts.layer_checksum_ms = kTestLayerChecksumMs;
    QString error;
    assert(host.Start(cfg, error));
}

} // namespace

static void TestFreeRoomConvergesOverNetwork() {
    std::cout << "[Teste 1] Sala livre: Host + 2 convidados pintando, inclusive no mesmo tile..." << std::endl;
    auto doc = MakeDocument();
    CoopHost host;
    StartHost(host, RoomMode::Free, doc);
    Guest ana;
    Guest bia;
    ana.Join(host.ServerPort(), "Ana");
    bia.Join(host.ServerPort(), "Bia");
    const int base = doc->GetLayer(0)->Id();
    assert(WaitUntil([&]() { return ana.client->Mode() == RoomMode::Free; }));

    PaintViaSession(*ana.client, base, MakeStroke(80, 80, 6, 3), Color32(220, 30, 30, 255));
    PaintViaSession(*bia.client, base, MakeStroke(90, 220, 6, -3), Color32(20, 160, 60, 255));
    PaintViaSession(host, base, MakeStroke(70, 150, 8, 0), Color32(0, 0, 0, 255));
    PaintViaSession(*ana.client, base, MakeStroke(40, 40, 18, 13), Color32(120, 0, 160, 255));
    assert(WaitUntil([&]() { return AllEqual(host, {&ana, &bia}); }));
    std::cout << "  4 tracos (um cruzando tiles): Host, Ana e Bia identicos" << std::endl;

    // Quem entra DEPOIS recebe tudo que ja foi pintado.
    Guest caio;
    caio.Join(host.ServerPort(), "Caio");
    assert(WaitUntil([&]() { return AllEqual(host, {&ana, &bia, &caio}); }));
    host.Leave();
}

static void TestPerLayerRoomOverNetwork() {
    std::cout << "[Teste 2] Cada um nas suas camadas: recusa desfaz a previa, camada propria, posse..." << std::endl;
    auto doc = MakeDocument();
    CoopHost host;
    StartHost(host, RoomMode::PerLayer, doc);
    Guest ana;
    Guest bia;
    ana.Join(host.ServerPort(), "Ana");
    bia.Join(host.ServerPort(), "Bia");
    const int base = doc->GetLayer(0)->Id();
    assert(WaitUntil([&]() { return !ana.client->CanEditLayer(base) && ana.client->OwnerOf(base) == kHostId; }));

    // Ana tenta pintar na camada do anfitriao: recusado, a previa dela some, ninguem diverge.
    PaintViaSession(*ana.client, base, MakeStroke(80, 80, 6, 3), Color32(220, 30, 30, 255));
    assert(WaitUntil([&]() { return ana.rejections == 1; }));
    assert(WaitUntil([&]() { return AllEqual(host, {&ana, &bia}); }));

    // Ana cria a propria camada (vira a ativa dela) e pinta.
    ana.client->RequestAddLayer("Ana", -1);
    assert(WaitUntil([&]() { return ana.last_selected_layer >= 0; }));
    const int ana_layer = ana.last_selected_layer;
    assert(WaitUntil([&]() { return bia.client->OwnerOf(ana_layer) == ana.client->LocalPeerId(); }));
    assert(host.OwnerOf(ana_layer) == ana.client->LocalPeerId());
    assert(ana.client->CanEditLayer(ana_layer) && !bia.client->CanEditLayer(ana_layer));
    PaintViaSession(*ana.client, ana_layer, MakeStroke(100, 100, 5, 2), Color32(220, 30, 30, 255));
    assert(WaitUntil([&]() { return AllEqual(host, {&ana, &bia}); }));

    // Ana sai: a camada passa ao anfitriao, que a entrega a Bia.
    ana.client->Leave();
    assert(WaitUntil([&]() { return bia.client->OwnerOf(ana_layer) == kHostId; }));
    assert(host.TransferLayer(ana_layer, bia.client->LocalPeerId()));
    assert(WaitUntil([&]() { return bia.client->CanEditLayer(ana_layer); }));
    PaintViaSession(*bia.client, ana_layer, MakeStroke(150, 120, 4, 4), Color32(20, 160, 60, 255));
    assert(WaitUntil([&]() { return AllEqual(host, {&bia}); }));

    // Troca de modo com a sala aberta chega a todos.
    host.SetRoomMode(RoomMode::HostOnly);
    assert(WaitUntil([&]() { return bia.client->Mode() == RoomMode::HostOnly; }));
    assert(!bia.client->CanEditLayer(ana_layer));
    host.Leave();
}

static void TestCustomTipAndLivePreviewOverNetwork() {
    std::cout << "[Teste 3] C2b: ponta customizada (CustomTipData) e preview ao vivo entre pares..."
              << std::endl;
    auto doc = MakeDocument();
    CoopHost host;
    StartHost(host, RoomMode::Free, doc);
    Guest ana;
    Guest bia;
    ana.Join(host.ServerPort(), "Ana");
    bia.Join(host.ServerPort(), "Bia");
    const int base = doc->GetLayer(0)->Id();
    assert(WaitUntil([&]() { return ana.client->CanEditLayer(base) && bia.client->CanEditLayer(base); }));

    int began = 0;
    int points_msgs = 0;
    int ended = 0;
    int committed = 0;
    uint16_t seen_author = 0;
    QObject::connect(bia.client.get(), &CoopSession::remoteStrokeBegan,
                     [&](quint16 author, quint32, int, double, quint32, bool) {
                         ++began;
                         seen_author = author;
                     });
    QObject::connect(bia.client.get(), &CoopSession::remoteStrokePoints,
                     [&](quint16, quint32, const std::vector<StrokePoint>& pts) {
                         if (!pts.empty()) {
                             ++points_msgs;
                         }
                     });
    QObject::connect(bia.client.get(), &CoopSession::remoteStrokeEnded,
                     [&](quint16, quint32) { ++ended; });
    QObject::connect(bia.client.get(), &CoopSession::remoteStrokeCommitted,
                     [&](quint16, quint32) { ++committed; });

    // Ponta em cruz 16x16 (diferente da ponta circular padrao).
    std::vector<uint8_t> mask(16 * 16, 0);
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            if ((x >= 6 && x <= 9) || (y >= 6 && y <= 9)) {
                mask[y * 16 + x] = 255;
            }
        }
    }
    BrushParams custom = Pen();
    custom.size = 24.0;
    custom.custom_tip = BrushTip::FromMask(16, 16, mask, "cruz");
    assert(custom.custom_tip);

    // Fase 1: traco em andamento -> Bia recebe StrokeBegin e StrokePoints ANTES de EndLocalStroke.
    const auto pts = MakeStroke(90, 90, 4, 3);
    Canvas& ana_doc = *ana.client->Document();
    BrushEngine engine;
    engine.SetParams(custom);
    engine.SetActiveColor(Color32(230, 50, 90, 255));
    engine.SetStabilizerLevel(0);
    engine.SetTargetLayerId(base);
    engine.BeginStroke(ana_doc, pts.front());
    const uint32_t ref = ana.client->BeginLocalStroke(base, custom, Color32(230, 50, 90, 255), pts.front());
    for (size_t i = 1; i < pts.size(); ++i) {
        engine.UpdateStroke(ana_doc, pts[i]);
        ana.client->AddLocalPoint(ref, pts[i]);
    }
    assert(WaitUntil([&]() { return began == 1 && points_msgs >= 1 && ended == 0 && committed == 0; }));
    assert(seen_author == ana.client->LocalPeerId());

    // Fase 2: fim do traco -> Bia recebe Ended e Committed, e todos convergem com a ponta customizada.
    engine.EndStroke(ana_doc);
    ana.client->EndLocalStroke(ref, base, engine.StrokeOldTiles());
    assert(WaitUntil([&]() { return ended == 1 && committed == 1; }));
    assert(WaitUntil([&]() { return AllEqual(host, {&ana, &bia}); }));

    // Fase 3: segundo traco com a mesma ponta usa o cache (CustomTipData nao precisa reenviar).
    PaintViaSessionWithParams(*ana.client, base, custom, MakeStroke(180, 140, 3, -2),
                              Color32(30, 180, 110, 255));
    assert(WaitUntil([&]() { return committed == 2; }));
    assert(WaitUntil([&]() { return AllEqual(host, {&ana, &bia}); }));

    std::cout << "  CustomTipData + preview ao vivo: Host, Ana e Bia identicos." << std::endl;
    host.Leave();
}

static void TestC4DeltaCasUndoSpectatorAndChecksum() {
    std::cout << "[Teste 4] C4: Delta/CAS, Undo cooperativo, Espectador e Checksum..." << std::endl;
    auto doc = MakeDocument();
    CoopHost host;
    StartHost(host, RoomMode::Free, doc);
    Guest ana;
    Guest bia;
    ana.Join(host.ServerPort(), "Ana");
    bia.Join(host.ServerPort(), "Bia");
    const int base = doc->GetLayer(0)->Id();
    assert(WaitUntil([&]() { return ana.client->CanEditLayer(base) && bia.client->CanEditLayer(base); }));

    // 1. DeltaSubmit (ex: Balde/Filtro): Ana altera tile (0,0) e envia delta com base_version=0.
    const uint64_t hash_before = HashCanvas(*doc);
    OldTiles old_tiles;
    const Tile* orig = ana.client->Document()->FindLayerById(base)->Grid().GetTile(0, 0);
    TilePtr backup = std::make_shared<Tile>();
    if (orig) {
        std::copy(orig->Data(), orig->Data() + Tile::PIXEL_COUNT, backup->Data());
    }
    old_tiles[SparseGrid::MakeKey(0, 0)] = orig ? backup : nullptr;
    Tile* t = ana.client->Document()->FindLayerById(base)->Grid().GetOrCreateTile(0, 0);
    t->SetPixel(10, 10, Color32(250, 200, 10, 255));
    ana.client->SubmitDelta(base, {{0, 0}}, old_tiles);
    assert(WaitUntil([&]() {
        return ana.client->CanUndoInSession() && AllEqual(host, {&ana, &bia}) &&
               HashCanvas(*doc) != hash_before;
    }));

    // 2. Undo cooperativo do proprio commit: volta ao hash_before em todos.
    ana.client->RequestUndo();
    assert(WaitUntil([&]() { return AllEqual(host, {&ana, &bia}) && HashCanvas(*doc) == hash_before; }));

    // 3. Conflito de Undo: Ana pinta (0,0), Bia pinta por cima em (0,0) -> Undo de Ana e recusado.
    PaintViaSession(*ana.client, base, MakeStroke(20, 20, 2, 2), Color32(200, 20, 20, 255));
    assert(WaitUntil([&]() { return ana.client->CanUndoInSession() && AllEqual(host, {&ana, &bia}); }));
    PaintViaSession(*bia.client, base, MakeStroke(25, 25, 2, 2), Color32(20, 200, 20, 255));
    assert(WaitUntil([&]() { return AllEqual(host, {&ana, &bia}); }));
    const uint64_t hash_after_bia = HashCanvas(*doc);
    const int rej_before = ana.rejections;
    ana.client->RequestUndo();
    assert(WaitUntil([&]() { return ana.rejections == rej_before + 1; }));
    assert(HashCanvas(*doc) == hash_after_bia);

    // 4. Papel Espectador: Bia vira espectadora -> nao pode editar; volta a Painter -> pode editar.
    host.SetPeerSpectator(bia.client->LocalPeerId(), true);
    assert(WaitUntil([&]() { return bia.client->IsSpectator() && !bia.client->CanEditLayer(base); }));
    host.SetPeerSpectator(bia.client->LocalPeerId(), false);
    assert(WaitUntil([&]() { return !bia.client->IsSpectator() && bia.client->CanEditLayer(base); }));

    // 5. Checksum + Resync: corrompe 1 pixel na replica de Bia; checksum periodico do Host corrige.
    bia.client->Document()->FindLayerById(base)->Grid().GetOrCreateTile(0, 0)->SetPixel(
        5, 5, Color32(1, 2, 3, 255));
    assert(HashCanvas(*bia.client->Document()) != HashCanvas(*doc));
    assert(WaitUntil([&]() { return AllEqual(host, {&ana, &bia}); }, 8000));

    std::cout << "  C4: Delta/CAS, Undo, Espectador e Checksum/Resync OK." << std::endl;
    host.Leave();
}

// Pinta ruido (nao comprime) nos tiles [0,n)x[0,n) e envia como delta, como um filtro grande faria.
static void SubmitNoise(CoopSession& session, int32_t layer_id, int tiles_per_side) {
    SparseGrid& grid = session.Document()->FindLayerById(layer_id)->Grid();
    OldTiles old_tiles;
    TileList coords;
    uint32_t seed = 2463534242u;
    for (int ty = 0; ty < tiles_per_side; ++ty) {
        for (int tx = 0; tx < tiles_per_side; ++tx) {
            const Tile* orig = grid.GetTile(tx, ty);
            TilePtr backup = orig ? std::make_shared<Tile>() : nullptr;
            if (orig) {
                std::copy(orig->Data(), orig->Data() + Tile::PIXEL_COUNT, backup->Data());
            }
            old_tiles[SparseGrid::MakeKey(tx, ty)] = backup;
            Tile* t = grid.GetOrCreateTile(tx, ty);
            for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
                seed ^= seed << 13;
                seed ^= seed >> 17;
                seed ^= seed << 5;
                t->Data()[i] = Color32(seed & 255, (seed >> 8) & 255, (seed >> 16) & 255, 255);
            }
            coords.emplace_back(tx, ty);
        }
    }
    session.SubmitDelta(layer_id, coords, old_tiles);
}

static int TestC4Gaps() {
    std::cout << "[Teste 5] C4: delta grande, resync com sobra e versoes de quem entra depois..."
              << std::endl;
    constexpr int kSidePx = 768;
    constexpr int kSideTiles = 3;   // 9 tiles de ruido = ~2,3 MiB, acima do teto de um quadro
    int failures = 0;
    const auto check = [&failures](bool ok, const char* what) {
        std::cout << "  " << (ok ? "ok    " : "FALHOU") << " " << what << std::endl;
        failures += ok ? 0 : 1;
    };
    auto doc = std::make_shared<Canvas>(kSidePx, kSidePx, 300.0);
    const int base = doc->GetLayer(0)->Id();
    {
        CoopHost host;
        StartHost(host, RoomMode::Free, doc);
        Guest ana;
        ana.Join(host.ServerPort(), "Ana");
        assert(WaitUntil([&]() { return ana.client && ana.client->CanEditLayer(base); }));

        // Sobra so na replica: o checksum periodico tem de apaga-la.
        ana.client->Document()->FindLayerById(base)->Grid().GetOrCreateTile(2, 2)->SetPixel(
            5, 5, Color32(1, 2, 3, 255));
        check(WaitUntil([&]() { return AllEqual(host, {&ana}); }, 8000), "resync apaga sobra");

        // Quem entra depois de uma edicao nao pode levar conflito na primeira acao.
        PaintViaSession(host, base, MakeStroke(20, 20, 2, 2), Color32(200, 20, 20, 255));
        Guest bia;
        bia.Join(host.ServerPort(), "Bia");
        assert(WaitUntil([&]() { return bia.client && bia.client->CanEditLayer(base); }));
        assert(WaitUntil([&]() { return AllEqual(host, {&bia}); }));
        SubmitNoise(*bia.client, base, 1);
        WaitUntil([&]() { return bia.rejections > 0 || bia.client->CanUndoInSession(); });
        check(bia.rejections == 0 && bia.client->CanUndoInSession(), "delta de quem entrou depois");

        // Delta maior que um quadro: chega inteiro, num so passo de desfazer.
        assert(WaitUntil([&]() { return AllEqual(host, {&ana, &bia}); }));
        const uint64_t before = HashCanvas(*doc);
        SubmitNoise(*ana.client, base, kSideTiles);
        const bool arrived = WaitUntil(
            [&]() { return HashCanvas(*doc) != before && AllEqual(host, {&ana, &bia}); }, 8000);
        check(arrived, "delta grande chega a todos");
        if (arrived) {
            ana.client->RequestUndo();
            check(WaitUntil([&]() { return HashCanvas(*doc) == before && AllEqual(host, {&ana, &bia}); }),
                  "um desfazer volta o delta grande inteiro");
        }
        // Varios desfazer seguidos sobre o MESMO tile, pelo convidado e pelo anfitriao.
        for (CoopSession* who : {static_cast<CoopSession*>(ana.client.get()),
                                 static_cast<CoopSession*>(&host)}) {
            const char* name = who == &host ? "anfitriao desfaz 3 seguidos" : "convidado desfaz 3 seguidos";
            std::vector<uint64_t> states{HashCanvas(*doc)};
            for (int i = 0; i < 3; ++i) {
                PaintViaSession(*who, base, MakeStroke(30, 40 + 12 * i, 3, 1), Color32(0, 40 * i, 90, 255));
                assert(WaitUntil([&]() {
                    return HashCanvas(*doc) != states.back() && AllEqual(host, {&ana, &bia});
                }));
                states.push_back(HashCanvas(*doc));
            }
            bool ok = true;
            for (int i = 2; ok && i >= 0; --i) {
                who->RequestUndo();
                ok = WaitUntil([&]() {
                    return HashCanvas(*doc) == states[i] && AllEqual(host, {&ana, &bia});
                }, 3000);
            }
            check(ok, name);
        }
        host.Leave();
    }
    return failures;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    TestFreeRoomConvergesOverNetwork();
    FlushDeferredDeletes();
    TestPerLayerRoomOverNetwork();
    FlushDeferredDeletes();
    TestCustomTipAndLivePreviewOverNetwork();
    FlushDeferredDeletes();
    TestC4DeltaCasUndoSpectatorAndChecksum();
    FlushDeferredDeletes();
    if (TestC4Gaps() != 0) {
        return 1;
    }
    FlushDeferredDeletes();
    std::cout << "CoopEditSession: todos os testes passaram." << std::endl;
    return 0;
}
