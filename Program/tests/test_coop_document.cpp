// F14/C2 — documento do Draw Coop sem rede: CoopAuthority (Host) + CoopReplica (convidados).
// Toda mensagem passa por Encode/Decode de verdade. Contrato: ficha 16 §6 e §6b (permissoes).
// Criterio central: depois de qualquer sequencia, Host e convidados tem pixels IDENTICOS.

#include "brush/brush_engine.hpp"
#include "core/canvas/canvas.hpp"
#include "io/draw_io.hpp"
#include "net/coop_authority.hpp"
#include "net/coop_replica.hpp"
#include "net/coop_tiles.hpp"

#include <cassert>
#include <iostream>
#include <memory>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr uint16_t kAna = 1;
constexpr uint16_t kBia = 2;
constexpr int kPointsPerStroke = 40;

uint64_t HashCanvas(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ULL;
    const auto mix = [&h](uint64_t v) {
        h ^= v;
        h *= 1099511628211ULL;
    };
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        mix(static_cast<uint64_t>(layer->Id()));
        for (int32_t y = 0; y < canvas.Height(); ++y) {
            for (int32_t x = 0; x < canvas.Width(); ++x) {
                const Color32 c = layer->Grid().GetPixel(x, y);
                mix((uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a);
            }
        }
        // F21h: o plano de umidade também tem de convergir (ele decide a pega dos próximos traços).
        if (layer->WetGrid().ActiveTileCount() == 0) {
            continue;
        }
        for (int32_t y = 0; y < canvas.Height(); ++y) {
            for (int32_t x = 0; x < canvas.Width(); ++x) {
                const Color32 c = layer->WetGrid().GetPixel(x, y);
                mix((uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a);
            }
        }
    }
    mix(canvas.WetClock());
    return h;
}

std::vector<StrokePoint> MakeStroke(double x0, double y0, double dx, double dy) {
    std::vector<StrokePoint> pts;
    for (int i = 0; i < kPointsPerStroke; ++i) {
        const double t = static_cast<double>(i);
        pts.emplace_back(Vec2(x0 + dx * t, y0 + dy * t), 0.8, 0.0, 0.0, t * 16.0);
    }
    return pts;
}

BrushParams Pen(double size = 14.0) {
    BrushParams p;
    p.mode = BrushPaintMode::Color;
    p.size = size;
    p.hardness = 0.8;
    p.spacing = 0.08;
    p.stabilizer = StabilizerLevel::Off;
    return p;
}

// Um convidado: canvas proprio (carregado do snapshot) + replica.
struct Guest {
    uint16_t id;
    std::unique_ptr<Canvas> canvas;
    std::unique_ptr<CoopReplica> replica;
};

class Room {
public:
    explicit Room(RoomMode mode) : host_canvas_(BuildDocument()), authority_(host_canvas_, mode) {
        Bytes snapshot;
        assert(IsOk(DrawIO::SaveToBuffer(host_canvas_, snapshot)));
        for (uint16_t id : {kAna, kBia}) {
            Guest g{id, std::make_unique<Canvas>(1, 1), nullptr};
            assert(IsOk(DrawIO::LoadFromBuffer(snapshot.data(), snapshot.size(), *g.canvas)));
            g.replica = std::make_unique<CoopReplica>(*g.canvas, id);
            g.replica->SetMode(DecodeRoomSettings(Encode(RoomSettingsMsg{mode}))->mode);
            g.replica->SetOwners(*DecodeLayerOwners(Encode(authority_.OwnersTable())));
            guests_.push_back(std::move(g));
        }
    }

    Canvas& HostCanvas() { return host_canvas_; }
    CoopAuthority& Authority() { return authority_; }
    Guest& G(uint16_t id) { return guests_[id - 1]; }
    int BaseLayer() const { return host_canvas_.GetLayer(0)->Id(); }

    // Difunde um commit do Host para todos os convidados (pelo fio).
    void Broadcast(const CommitResult& commit) {
        const Layer* layer = host_canvas_.FindLayerById(commit.header.layer_id);
        for (Guest& g : guests_) {
            std::optional<AppliedCommit> applied;
            assert(g.replica->BeginCommit(*DecodeCommit(Encode(commit.header)), applied));
            for (size_t i = 0; i < commit.tiles.size(); ++i) {
                CommitTileMsg msg;
                msg.seq = commit.header.seq;
                msg.tx = commit.tiles[i].first;
                msg.ty = commit.tiles[i].second;
                msg.version = commit.versions[i];
                EncodeTilePayload(layer ? layer->Grid().GetTile(msg.tx, msg.ty) : nullptr, msg.encoding, msg.data);
                EncodeTilePayload(layer ? layer->WetGrid().GetTile(msg.tx, msg.ty) : nullptr, msg.wet_encoding,
                                  msg.wet_data);
                assert(g.replica->AddCommitTile(*DecodeCommitTile(Encode(msg)), applied));
            }
            assert(applied.has_value());
        }
    }

    void BroadcastOwner(int32_t layer_id) {
        const LayerOwnerMsg msg{layer_id, authority_.OwnerOf(layer_id)};
        for (Guest& g : guests_) {
            g.replica->SetOwner(*DecodeLayerOwner(Encode(msg)));
        }
    }

    // Convidado pinta: previa local + BEGIN/POINTS/END ao Host. Devolve o commit (ou nullopt se recusado).
    std::optional<CommitResult> GuestStroke(uint16_t id, int32_t layer_id, const std::vector<StrokePoint>& pts,
                                            Color32 color, const BrushParams& params = Pen()) {
        Guest& g = G(id);
        const uint32_t ref = ++next_ref_;
        BrushEngine preview;
        preview.SetParams(params);
        preview.SetActiveColor(color);
        preview.SetStabilizerLevel(static_cast<int>(params.stabilizer));
        preview.SetTargetLayerId(layer_id);
        preview.SetWetStateFromHost(true);   // como a UI do convidado (F21h)
        preview.BeginStroke(*g.canvas, pts.front());
        for (size_t i = 1; i < pts.size(); ++i) {
            preview.UpdateStroke(*g.canvas, pts[i]);
        }
        preview.EndStroke(*g.canvas);
        g.replica->RememberPending(ref, layer_id, preview.StrokeOldTiles());

        StrokeBeginMsg begin{ref, layer_id, params, color};
        const auto rejected = authority_.BeginRemoteStroke(id, *DecodeStrokeBegin(Encode(begin)));
        if (rejected) {
            const auto msg = DecodeRejected(Encode(RejectedMsg{ref, *rejected, {}}));
            g.replica->RollbackPending(msg->client_ref);
            last_rejection_ = *rejected;
            return std::nullopt;
        }
        StrokePointsMsg points{ref, pts};
        (void)authority_.AddRemotePoints(id, *DecodeStrokePoints(Encode(points)));
        auto commit = authority_.EndRemoteStroke(id, DecodeStrokeEnd(Encode(StrokeEndMsg{ref}))->client_ref);
        assert(commit.has_value());
        Broadcast(*commit);
        return commit;
    }

    // O anfitriao pinta direto no Canvas oficial (como a UI faz) e difunde os tiles.
    void HostStroke(int32_t layer_id, const std::vector<StrokePoint>& pts, Color32 color,
                    const BrushParams& params = Pen()) {
        BrushEngine engine;
        engine.SetParams(params);
        engine.SetActiveColor(color);
        engine.SetStabilizerLevel(0);
        engine.SetTargetLayerId(layer_id);
        engine.BeginStroke(host_canvas_, pts.front());
        for (size_t i = 1; i < pts.size(); ++i) {
            engine.UpdateStroke(host_canvas_, pts[i]);
        }
        engine.EndStroke(host_canvas_);
        std::vector<std::pair<int32_t, int32_t>> tiles;
        for (const auto& [key, tile] : engine.StrokeOldTiles()) {
            tiles.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        }
        Broadcast(authority_.CommitLocal(layer_id, tiles));
    }

    // Convidado pede uma camada nova. Devolve o id alocado (ou -1 se recusado).
    int32_t GuestAddsLayer(uint16_t id, const std::string& name) {
        std::optional<RejectedReason> rejection;
        const LayerOpRequestMsg req{++next_ref_, LayerOpKind::Add, name, -1};
        const auto op = authority_.AddLayer(id, *DecodeLayerOpRequest(Encode(req)), rejection);
        if (!op) {
            last_rejection_ = *rejection;
            return -1;
        }
        for (Guest& g : guests_) {
            assert(g.replica->ApplyLayerOp(*DecodeLayerOp(Encode(*op))));
        }
        return op->layer_id;
    }

    void AssertAllIdentical(const char* when) {
        const uint64_t host = HashCanvas(host_canvas_);
        for (Guest& g : guests_) {
            if (HashCanvas(*g.canvas) != host) {
                std::cerr << "DIVERGENCIA (" << when << ") no convidado " << g.id << std::endl;
                assert(false);
            }
        }
    }

    RejectedReason LastRejection() const { return last_rejection_; }

private:
    static Canvas BuildDocument() {
        Canvas canvas(600, 400, 300.0);
        for (int y = 40; y < 120; ++y) {
            for (int x = 40; x < 300; ++x) {
                canvas.ActiveLayer()->Grid().SetPixel(x, y, Color32(30, 80, 200, 255));
            }
        }
        return canvas;
    }

    Canvas host_canvas_;
    CoopAuthority authority_;
    std::vector<Guest> guests_;
    uint32_t next_ref_ = 0;
    RejectedReason last_rejection_ = RejectedReason::Invalid;
};

} // namespace

static void TestFreeModeConverges() {
    std::cout << "[Teste 1] Modo Livre: tres pessoas pintando no MESMO tile convergem..." << std::endl;
    Room room(RoomMode::Free);
    const int base = room.BaseLayer();
    room.AssertAllIdentical("apos entrar");
    assert(room.GuestStroke(kAna, base, MakeStroke(50, 50, 4, 2), Color32(220, 30, 30, 255)));
    assert(room.GuestStroke(kBia, base, MakeStroke(60, 150, 4, -2), Color32(30, 160, 60, 255)));
    room.HostStroke(base, MakeStroke(55, 100, 3, 0), Color32(0, 0, 0, 255));
    // Borrao e aquarela leem o canvas: o resultado depende do que ja esta la (o Host decide).
    BrushParams smudge = Pen(30.0);
    smudge.mode = BrushPaintMode::Smudge;
    smudge.persistence = 0.9;
    assert(room.GuestStroke(kAna, base, MakeStroke(80, 90, 3, 1), Color32(0, 0, 0, 255), smudge));
    BrushParams water = Pen(24.0);
    water.mode = BrushPaintMode::WaterColor;
    water.color_blending = 0.7;
    water.dilution = 0.4;
    assert(room.GuestStroke(kBia, base, MakeStroke(70, 60, 3, 2), Color32(250, 200, 0, 255), water));
    // Traco longo que atravessa varios tiles (commit com mais de um tile).
    const auto long_commit = room.GuestStroke(kBia, base, MakeStroke(20, 30, 14, 9), Color32(120, 0, 160, 255));
    assert(long_commit && long_commit->header.tile_count >= 4);
    room.AssertAllIdentical("apos 6 tracos sobrepostos, um cruzando tiles");
}

// F21h: tinta molhada no coop. O Host pinta (os traços dele e os dos convidados) e cada commit leva
// o relógio e a umidade dos ladrilhos: convidados terminam com cor, umidade e relógio iguais.
static void TestWetPaintConverges() {
    std::cout << "[Teste 1b] Tinta molhada: cor, umidade e relógio convergem..." << std::endl;
    Room room(RoomMode::Free);
    const int base = room.BaseLayer();
    BrushParams wet = Pen(24.0);
    wet.wet_paint = true;
    wet.wet_strokes = 6;
    wet.dry_pickup = 0.2;
    wet.color_blending = 0.8;
    assert(room.GuestStroke(kAna, base, MakeStroke(50, 60, 4, 2), Color32(220, 30, 30, 255), wet));
    BrushParams brush = wet;
    brush.mode = BrushPaintMode::Brush;
    assert(room.GuestStroke(kBia, base, MakeStroke(60, 150, 4, -2), Color32(30, 160, 60, 255), brush));
    BrushParams carry = wet;
    carry.carry_ink = true;
    room.HostStroke(base, MakeStroke(55, 100, 3, 0), Color32(20, 40, 200, 255), carry);
    const Layer* layer = room.HostCanvas().FindLayerById(base);
    assert(layer->WetGrid().ActiveTileCount() > 0);
    assert(room.HostCanvas().WetClock() == 3);
    room.AssertAllIdentical("depois de três traços molhados");
}

static void TestPerLayerPermissions() {
    std::cout << "[Teste 2] Cada um nas suas camadas: recusa, previa desfeita, camada propria..." << std::endl;
    Room room(RoomMode::PerLayer);
    const int base = room.BaseLayer();

    // Camada do anfitriao: convidado e recusado e a previa dele e desfeita.
    assert(!room.GuestStroke(kAna, base, MakeStroke(50, 50, 4, 2), Color32(220, 30, 30, 255)));
    assert(room.LastRejection() == RejectedReason::NotAllowed);
    room.AssertAllIdentical("apos recusa");

    // Ana cria a propria camada e pinta nela.
    const int32_t ana_layer = room.GuestAddsLayer(kAna, "Ana");
    assert(ana_layer >= 0 && room.Authority().OwnerOf(ana_layer) == kAna);
    assert(room.G(kBia).replica->OwnerOf(ana_layer) == kAna);
    assert(room.GuestStroke(kAna, ana_layer, MakeStroke(50, 50, 4, 2), Color32(220, 30, 30, 255)));

    // Bia nao pode pintar na camada da Ana; o anfitriao pode (ele mexe em tudo).
    assert(room.G(kBia).replica->CanEdit(ana_layer) == false);
    assert(!room.GuestStroke(kBia, ana_layer, MakeStroke(60, 60, 3, 1), Color32(30, 160, 60, 255)));
    room.HostStroke(ana_layer, MakeStroke(65, 70, 2, 2), Color32(0, 0, 0, 255));
    room.AssertAllIdentical("apos camada propria + recusa + anfitriao");
}

static void TestHostOnlyMode() {
    std::cout << "[Teste 3] So o anfitriao pinta: convidado nao pinta nem cria camada..." << std::endl;
    Room room(RoomMode::HostOnly);
    const int base = room.BaseLayer();
    assert(!room.GuestStroke(kAna, base, MakeStroke(50, 50, 4, 2), Color32(220, 30, 30, 255)));
    assert(room.GuestAddsLayer(kBia, "Bia") == -1);
    assert(room.LastRejection() == RejectedReason::NotAllowed);
    room.HostStroke(base, MakeStroke(55, 100, 3, 0), Color32(0, 0, 0, 255));
    room.AssertAllIdentical("modo so anfitriao");
}

static void TestPeerLeavesAndTransfer() {
    std::cout << "[Teste 4] Convidado sai: camadas vao ao anfitriao, que passa uma para a Bia..." << std::endl;
    Room room(RoomMode::PerLayer);
    const int32_t ana_layer = room.GuestAddsLayer(kAna, "Ana");
    assert(room.GuestStroke(kAna, ana_layer, MakeStroke(50, 50, 4, 2), Color32(220, 30, 30, 255)));

    // Ana comeca um traco e sai no meio: o que ja foi pintado e commitado, nada se perde.
    StrokeBeginMsg begin{900, ana_layer, Pen(), Color32(200, 0, 200, 255)};
    assert(!room.Authority().BeginRemoteStroke(kAna, begin));
    (void)room.Authority().AddRemotePoints(kAna, StrokePointsMsg{900, MakeStroke(100, 200, 3, 0)});
    CoopAuthority::PeerLeftResult left = room.Authority().PeerLeft(kAna);
    assert(left.flushed.has_value() && left.flushed->header.tile_count > 0);
    room.Broadcast(*left.flushed);
    assert(left.transferred_layers.size() == 1 && left.transferred_layers[0] == ana_layer);
    room.BroadcastOwner(ana_layer);
    assert(room.G(kBia).replica->OwnerOf(ana_layer) == kHostId);

    // O anfitriao passa a camada para a Bia, que agora pode pintar nela.
    assert(room.Authority().Transfer(ana_layer, kBia));
    room.BroadcastOwner(ana_layer);
    assert(room.G(kBia).replica->CanEdit(ana_layer));
    assert(room.GuestStroke(kBia, ana_layer, MakeStroke(60, 60, 3, 1), Color32(30, 160, 60, 255)));
    assert(!room.Authority().Transfer(9999, kBia));   // camada inexistente
    room.AssertAllIdentical("apos saida + transferencia");
}

static void TestModeChangeMidSession() {
    std::cout << "[Teste 5] Anfitriao troca o modo com a sala aberta..." << std::endl;
    Room room(RoomMode::PerLayer);
    const int32_t ana_layer = room.GuestAddsLayer(kAna, "Ana");
    assert(!room.GuestStroke(kBia, ana_layer, MakeStroke(60, 60, 3, 1), Color32(30, 160, 60, 255)));
    room.Authority().SetMode(RoomMode::Free);
    room.G(kBia).replica->SetMode(RoomMode::Free);
    assert(room.GuestStroke(kBia, ana_layer, MakeStroke(60, 60, 3, 1), Color32(30, 160, 60, 255)));
    room.AssertAllIdentical("apos troca de modo");
}

static void TestActiveLayerPreserved() {
    std::cout << "[Teste 6] Camada nova de outro nao rouba a camada ativa; a do autor vira ativa..." << std::endl;
    Room room(RoomMode::PerLayer);
    const int host_active = room.HostCanvas().ActiveLayer()->Id();
    const int bia_active = room.G(kBia).canvas->ActiveLayer()->Id();
    const int32_t ana_layer = room.GuestAddsLayer(kAna, "Ana");
    assert(room.HostCanvas().ActiveLayer()->Id() == host_active);
    assert(room.G(kBia).canvas->ActiveLayer()->Id() == bia_active);
    assert(room.G(kAna).canvas->ActiveLayer()->Id() == ana_layer);
}

// F65: a borracha e o pincel que não atravessam as linhas. A opção viaja no BEGIN e cada lado calcula a área no
// documento dele: prévia do convidado e resultado do anfitrião têm de ser os mesmos pixels.
static void TestEraserStaysInAreaInTheRoom() {
    std::cout << "[Teste F65] Borracha e pincel presos a area: convidado e anfitriao iguais..." << std::endl;
    constexpr int kWallX = 160;
    const auto segment = [](Vec2 from, Vec2 to) {
        return std::vector<StrokePoint>{StrokePoint(from, 1.0, 0.0, 0.0, 0.0), StrokePoint(to, 1.0, 0.0, 0.0, 16.0)};
    };
    Room room(RoomMode::Free);
    const int base = room.BaseLayer();
    const int lines = room.GuestAddsLayer(kAna, "Linhas");
    assert(lines > 0);
    // A linha tem uma abertura no caminho da borracha: o vão a fechar viaja junto.
    room.HostStroke(lines, segment(Vec2(kWallX, -20), Vec2(kWallX, 72)), Color32(0, 0, 0, 255), Pen(6));
    room.HostStroke(lines, segment(Vec2(kWallX, 88), Vec2(kWallX, 420)), Color32(0, 0, 0, 255), Pen(6));
    room.HostCanvas().FindLayerById(lines)->SetReference(true);
    for (uint16_t id : {kAna, kBia}) {
        room.G(id).canvas->FindLayerById(lines)->SetReference(true);
    }
    BrushParams eraser = Pen(20);
    eraser.mode = BrushPaintMode::Eraser;
    eraser.stay_in_area = true;
    eraser.area_gap_px = 20;
    assert(room.GuestStroke(kAna, base, segment(Vec2(60, 80), Vec2(280, 80)), Color32(0, 0, 0, 255), eraser).has_value());
    room.AssertAllIdentical("borracha presa a area");
    const SparseGrid& paint = room.HostCanvas().FindLayerById(base)->Grid();
    assert(paint.GetPixel(100, 80).a == 0);
    assert(paint.GetPixel(200, 80).a == 255 && paint.GetPixel(260, 80).a == 255);
    const Color32 untouched = paint.GetPixel(200, 200);
    BrushParams brush = eraser;
    brush.mode = BrushPaintMode::Brush;
    assert(room.GuestStroke(kBia, base, segment(Vec2(60, 200), Vec2(280, 200)), Color32(0, 90, 200, 255), brush).has_value());
    room.AssertAllIdentical("pincel preso a area");
    const SparseGrid& painted = room.HostCanvas().FindLayerById(base)->Grid();
    assert(!(painted.GetPixel(100, 200) == untouched) && painted.GetPixel(200, 200) == untouched);
}

static void TestReplicaRejectsIncoherentInput() {
    std::cout << "[Teste 7] Replica recusa commit fora de ordem, tile fora do canvas e tile corrompido..." << std::endl;
    Canvas canvas(600, 400, 300.0);
    const uint64_t before = HashCanvas(canvas);
    CoopReplica replica(canvas, kAna);
    std::optional<AppliedCommit> applied;
    const int layer = canvas.GetLayer(0)->Id();

    assert(replica.BeginCommit(CommitMsg{5, 0, 0, CommitKind::Stroke, layer, 1}, applied));
    CommitTileMsg far;
    far.seq = 5;
    far.tx = 1000;
    assert(!replica.AddCommitTile(far, applied));
    CommitTileMsg wrong_seq;
    wrong_seq.seq = 6;
    assert(!replica.AddCommitTile(wrong_seq, applied));
    CommitTileMsg corrupt;
    corrupt.seq = 5;
    corrupt.encoding = TileEncoding::Zlib;
    corrupt.data = {1, 2, 3, 4};
    assert(!replica.AddCommitTile(corrupt, applied));
    assert(HashCanvas(canvas) == before);   // nada aplicado pela metade

    CoopReplica fresh(canvas, kAna);
    assert(!fresh.BeginCommit(CommitMsg{0, 0, 0, CommitKind::Stroke, layer, 0}, applied));   // seq 0
    assert(!fresh.BeginCommit(CommitMsg{1, 0, 0, CommitKind::Stroke, layer, 100000}, applied));
}

int main(int, char**) {
    TestFreeModeConverges();
    TestWetPaintConverges();
    TestEraserStaysInAreaInTheRoom();
    TestPerLayerPermissions();
    TestHostOnlyMode();
    TestPeerLeavesAndTransfer();
    TestModeChangeMidSession();
    TestActiveLayerPreserved();
    TestReplicaRejectsIncoherentInput();
    std::cout << "CoopDocument: todos os testes passaram." << std::endl;
    return 0;
}
