// F14 — a previa do convidado NAO muda ao soltar quando commits chegam atrasados (latencia real).
// Sem rede: CoopAuthority (Host) + CoopReplica (convidado); o "atraso" e segurar o commit e
// entrega-lo no meio do traco seguinte. Contrato: ficha 16 §5 (o oficial e sempre o do Host).
//  1. commit do MEU traco anterior chega durante o traco novo no mesmo tile: o traco novo nao some
//  2. previa que pintou um tile que o Host nao pintou: as sobras sao desfeitas na confirmacao
//  3. commit de OUTRO participante no tile do meu traco pendente: no fim, identico ao Host

#include "brush/brush_engine.hpp"
#include "core/canvas/canvas.hpp"
#include "io/draw_io.hpp"
#include "net/coop_authority.hpp"
#include "net/coop_replica.hpp"
#include "net/coop_tiles.hpp"

#include <cassert>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr uint16_t kAna = 1;
constexpr uint16_t kBia = 2;
constexpr int kPoints = 30;
constexpr int kDocWidth = 600;
constexpr int kDocHeight = 400;

uint64_t HashLayers(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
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
    p.stabilizer = StabilizerLevel::Off;
    return p;
}

std::vector<StrokePoint> Line(double x0, double y0, double dx, double dy) {
    std::vector<StrokePoint> pts;
    for (int i = 0; i < kPoints; ++i) {
        pts.emplace_back(Vec2(x0 + dx * i, y0 + dy * i), 1.0, 0.0, 0.0, i * 8.0);
    }
    return pts;
}

// Convidado com documento proprio (do snapshot) e um traco em andamento por vez, como a UI.
struct Room {
    Canvas host{kDocWidth, kDocHeight, 300.0};
    CoopAuthority authority{host, RoomMode::Free};
    std::unique_ptr<Canvas> guest = std::make_unique<Canvas>(1, 1);
    std::unique_ptr<CoopReplica> replica;
    uint32_t next_ref = 0;

    Room() {
        Bytes snapshot;
        assert(IsOk(DrawIO::SaveToBuffer(host, snapshot)));
        assert(IsOk(DrawIO::LoadFromBuffer(snapshot.data(), snapshot.size(), *guest)));
        replica = std::make_unique<CoopReplica>(*guest, kAna);
        replica->SetMode(RoomMode::Free);
    }
    int32_t Layer() const { return host.GetLayer(0)->Id(); }

    // Previa local de um traco do convidado; o traco fica EM ANDAMENTO ate Finish.
    struct Preview {
        uint32_t ref = 0;
        BrushEngine engine;
        std::vector<StrokePoint> pts;
        size_t next = 1;
    };
    std::unique_ptr<Preview> Start(const std::vector<StrokePoint>& pts, Color32 color) {
        auto p = std::make_unique<Preview>();
        p->ref = ++next_ref;
        p->pts = pts;
        p->engine.SetParams(Pen());
        p->engine.SetActiveColor(color);
        p->engine.SetStabilizerLevel(0);
        p->engine.SetTargetLayerId(Layer());
        p->engine.BeginStroke(*guest, pts.front());
        replica->BeginLocalStroke(p->ref, Layer(), &p->engine.StrokeOldTiles());
        return p;
    }
    void Advance(Preview& p, size_t upto) {
        for (; p.next < upto && p.next < p.pts.size(); ++p.next) {
            p.engine.UpdateStroke(*guest, p.pts[p.next]);
        }
    }
    void Finish(Preview& p) {
        Advance(p, p.pts.size());
        p.engine.EndStroke(*guest);
        replica->RememberPending(p.ref, Layer(), p.engine.StrokeOldTiles());
    }

    // O Host aplica um traco (de `author`) e devolve o commit, que o teste entrega quando quiser.
    CommitResult HostApplies(uint16_t author, uint32_t ref, const std::vector<StrokePoint>& pts, Color32 color) {
        assert(!authority.BeginRemoteStroke(author, StrokeBeginMsg{ref, Layer(), Pen(), color}));
        authority.AddRemotePoints(author, StrokePointsMsg{ref, pts});
        const auto commit = authority.EndRemoteStroke(author, ref);
        assert(commit.has_value());
        return *commit;
    }

    // Entrega PELO FIO (Encode/Decode) o commit com os tiles ATUAIS do Host para esse commit.
    // Os tiles sao capturados na hora em que o Host os gerou: ver Capture.
    struct Wire {
        CommitMsg header;
        std::vector<CommitTileMsg> tiles;
    };
    Wire Capture(const CommitResult& commit) const {
        Wire w;
        w.header = commit.header;
        const auto* layer = host.FindLayerById(commit.header.layer_id);
        for (size_t i = 0; i < commit.tiles.size(); ++i) {
            CommitTileMsg msg;
            msg.seq = commit.header.seq;
            msg.tx = commit.tiles[i].first;
            msg.ty = commit.tiles[i].second;
            msg.version = commit.versions[i];
            EncodeTilePayload(layer->Grid().GetTile(msg.tx, msg.ty), msg.encoding, msg.data);
            w.tiles.push_back(*DecodeCommitTile(Encode(msg)));
        }
        return w;
    }
    void Deliver(const Wire& w) {
        std::optional<AppliedCommit> applied;
        assert(replica->BeginCommit(*DecodeCommit(Encode(w.header)), applied));
        for (const CommitTileMsg& t : w.tiles) {
            assert(replica->AddCommitTile(t, applied));
        }
        assert(applied.has_value());
    }
};

} // namespace

static void TestLateOwnCommitKeepsStrokeInProgress() {
    std::cout << "[1] Commit do meu traco anterior chega no meio do traco novo (mesmo tile)..." << std::endl;
    Room room;
    const Color32 red(220, 30, 30, 255);
    const Color32 blue(30, 60, 220, 255);
    const auto a_pts = Line(40, 40, 5, 2);
    const auto b_pts = Line(60, 120, 5, -1);

    auto a = room.Start(a_pts, red);
    room.Finish(*a);
    const Room::Wire a_commit = room.Capture(room.HostApplies(kAna, a->ref, a_pts, red));

    auto b = room.Start(b_pts, blue);
    room.Advance(*b, kPoints / 2);
    const Color32 b_start_before = room.guest->GetLayer(0)->Grid().GetPixel(60, 120);
    room.Deliver(a_commit);   // atrasado pela rede: chega com o traco B em andamento
    const Color32 b_start_after = room.guest->GetLayer(0)->Grid().GetPixel(60, 120);
    std::cout << "  inicio do traco B: alfa antes=" << int(b_start_before.a) << " depois=" << int(b_start_after.a)
              << std::endl;
    assert(b_start_before.a > 0);
    assert(b_start_after == b_start_before);   // o traco em andamento nao some debaixo da caneta

    room.Finish(*b);
    const uint64_t preview = HashLayers(*room.guest);
    room.Deliver(room.Capture(room.HostApplies(kAna, b->ref, b_pts, blue)));
    std::cout << "  previa ao soltar == oficial: " << (HashLayers(*room.guest) == preview)
              << ", convidado == Host: " << (HashLayers(*room.guest) == HashLayers(room.host)) << std::endl;
    assert(HashLayers(*room.guest) == preview);
    assert(HashLayers(*room.guest) == HashLayers(room.host));
}

static void TestPreviewLeftoversAreUndone() {
    std::cout << "[2] Previa pintou um tile que o Host nao pintou: a sobra e desfeita..." << std::endl;
    Room room;
    const Color32 green(20, 160, 60, 255);
    const auto sent = Line(40, 40, 4, 0);          // o que o Host recebe (tile 0,0)
    const auto drawn = Line(40, 40, 4, 0);
    auto p = room.Start(drawn, green);
    room.Finish(*p);
    // Simula previa divergente: a mesma previa tambem tocou um tile vizinho que o Host nao tocou.
    BrushEngine stray;
    stray.SetParams(Pen());
    stray.SetActiveColor(green);
    stray.SetStabilizerLevel(0);
    stray.SetTargetLayerId(room.Layer());
    const auto stray_pts = Line(300, 300, 3, 0);   // tile (1,1)
    stray.BeginStroke(*room.guest, stray_pts.front());
    for (size_t i = 1; i < stray_pts.size(); ++i) {
        stray.UpdateStroke(*room.guest, stray_pts[i]);
    }
    stray.EndStroke(*room.guest);
    auto merged = p->engine.StrokeOldTiles();
    for (const auto& [key, tile] : stray.StrokeOldTiles()) {
        merged.emplace(key, tile);
    }
    room.replica->RememberPending(p->ref, room.Layer(), merged);
    room.Deliver(room.Capture(room.HostApplies(kAna, p->ref, sent, green)));
    const bool equal = HashLayers(*room.guest) == HashLayers(room.host);
    std::cout << "  convidado == Host: " << equal << std::endl;
    assert(equal);
}

static void TestOtherAuthorCommitOnMyPendingTile() {
    std::cout << "[3] Commit de outra pessoa no tile do meu traco pendente: no fim, identico ao Host..." << std::endl;
    Room room;
    const Color32 red(220, 30, 30, 255);
    const Color32 violet(140, 20, 180, 255);
    const auto mine = Line(50, 50, 4, 3);
    const auto theirs = Line(150, 30, -2, 4);

    // A Bia pinta primeiro no Host; o commit dela chega enquanto o meu traco ainda nao foi confirmado.
    const Room::Wire bia = room.Capture(room.HostApplies(kBia, 1, theirs, violet));
    auto p = room.Start(mine, red);
    room.Finish(*p);
    room.Deliver(bia);
    room.Deliver(room.Capture(room.HostApplies(kAna, p->ref, mine, red)));
    const bool equal = HashLayers(*room.guest) == HashLayers(room.host);
    std::cout << "  convidado == Host: " << equal << std::endl;
    assert(equal);
}

int main(int argc, char* argv[]) {
    // Uso: test_coop_replica_rebase [1|2|3] — sem argumento roda todos.
    const std::string only = (argc > 1) ? argv[1] : std::string();
    if (only.empty() || only == "1") {
        TestLateOwnCommitKeepsStrokeInProgress();
    }
    if (only.empty() || only == "2") {
        TestPreviewLeftoversAreUndone();
    }
    if (only.empty() || only == "3") {
        TestOtherAuthorCommitOnMyPendingTile();
    }
    std::cout << "CoopReplicaRebase: todos os testes passaram." << std::endl;
    return 0;
}
