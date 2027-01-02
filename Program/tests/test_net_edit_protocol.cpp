// F14/C2 — mensagens de EDICAO do Draw Coop (agents/16_coop_protocol_spec.md §5, §6b).
// Ida e volta, recusa estrita de prefixos/sobras, faixas invalidas, tiles e fuzz.

#include "brush/brush_tip.hpp"
#include "net/coop_c4_messages.hpp"
#include "net/coop_edit_messages.hpp"
#include "net/coop_tiles.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kFuzzRounds = 20000;
constexpr size_t kFuzzMaxBytes = 160;
constexpr uint32_t kFuzzSeed = 20261202u;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

template <typename Decoder>
void AssertStrict(const Bytes& payload, Decoder decode) {
    assert(decode(payload).has_value());
    for (size_t len = 0; len < payload.size(); ++len) {
        const Bytes prefix(payload.begin(), payload.begin() + static_cast<std::ptrdiff_t>(len));
        assert(!decode(prefix).has_value());
    }
    Bytes longer = payload;
    longer.push_back(0);
    assert(!decode(longer).has_value());
}

BrushParams FullParams() {
    BrushParams p;
    p.mode = BrushPaintMode::WaterColor;
    p.size = 37.5;
    p.min_size_ratio = 0.25;
    p.density = 0.8;
    p.min_density_ratio = 0.1;
    p.hardness = 0.6;
    p.color_blending = 0.7;
    p.dilution = 0.3;
    p.persistence = 0.9;
    p.mix_mode = ColorMixMode::Pigment;
    p.smudge_paint = 0.2;
    p.smudge_tip_mix = 0.6;
    p.spacing = 0.05;
    p.tip_angle_deg = 33.0;
    p.follow_direction = true;
    p.roundness = 0.4;
    p.texture_name = "papel_grosso";
    p.texture_strength = 0.35;
    p.blotmap_name = "mancha_1";
    p.stabilizer = StabilizerLevel::S3;
    // F17: variação de carimbo também viaja (o host renderiza o traço com ela).
    p.scatter = 2.5;
    p.dab_count = 3;
    p.size_jitter = 0.75;
    p.opacity_jitter = 0.5;
    p.rotation_jitter_deg = 90.0;
    // F18: modo Sketch.
    p.sketch = true;
    p.sketch_line_width = 4.0;
    p.sketch_offset = 0.1;
    p.sketch_density = 0.8;
    p.sketch_magnetify = false;
    p.sketch_link_previous = true;
    // F19: textura e airbrush.
    p.texture_mode = BrushTextureMode::Subtract;
    p.texture_min_strength_ratio = 0.3;
    p.airbrush = true;
    p.airbrush_rate = 261.0;
    // F21f: pincel que carrega tinta.
    p.carry_ink = true;
    p.ink_charge = 0.3;
    // F21g: cerdas.
    p.bristle_count = 9;
    p.bristle_spread = 0.7;
    p.bristle_width = 0.2;
    p.bristle_tilt = 0.4;
    // Bloco 5: sensores viajam no fim.
    p.sensors = {SensorLink{SensorTarget::Size, SensorInput::Pressure, {{0, 0.25}, {0.5, 0.75}, {1, 1}}},
                 SensorLink{SensorTarget::Hue, SensorInput::Direction, {{0, 0}, {1, 1}}}};
    return p;
}

bool SameParams(const BrushParams& a, const BrushParams& b) {
    return a.mode == b.mode && a.size == b.size && a.min_size_ratio == b.min_size_ratio &&
           a.density == b.density && a.min_density_ratio == b.min_density_ratio &&
           a.hardness == b.hardness && a.color_blending == b.color_blending &&
           a.dilution == b.dilution && a.persistence == b.persistence && a.spacing == b.spacing &&
           a.tip_angle_deg == b.tip_angle_deg && a.follow_direction == b.follow_direction &&
           a.roundness == b.roundness && a.texture_name == b.texture_name &&
           a.texture_strength == b.texture_strength && a.blotmap_name == b.blotmap_name &&
           a.stabilizer == b.stabilizer && a.scatter == b.scatter && a.dab_count == b.dab_count &&
           a.size_jitter == b.size_jitter && a.opacity_jitter == b.opacity_jitter &&
           a.rotation_jitter_deg == b.rotation_jitter_deg && a.sketch == b.sketch &&
           a.sketch_line_width == b.sketch_line_width && a.sketch_offset == b.sketch_offset &&
           a.sketch_density == b.sketch_density && a.sketch_magnetify == b.sketch_magnetify &&
           a.sketch_link_previous == b.sketch_link_previous && a.texture_mode == b.texture_mode &&
           a.texture_min_strength_ratio == b.texture_min_strength_ratio && a.airbrush == b.airbrush &&
           a.airbrush_rate == b.airbrush_rate && a.mix_mode == b.mix_mode &&
           a.smudge_paint == b.smudge_paint && a.smudge_tip_mix == b.smudge_tip_mix &&
           a.carry_ink == b.carry_ink && a.ink_charge == b.ink_charge && a.sensors == b.sensors &&
           a.bristle_count == b.bristle_count && a.bristle_spread == b.bristle_spread &&
           a.bristle_width == b.bristle_width && a.bristle_tilt == b.bristle_tilt;
}

} // namespace

static void TestRoundTrips() {
    std::cout << "[Teste 1] Ida e volta de cada mensagem de edicao (prefixos/sobras recusados)..." << std::endl;
    for (RoomMode mode : {RoomMode::PerLayer, RoomMode::Free, RoomMode::HostOnly}) {
        const auto r = DecodeRoomSettings(Encode(RoomSettingsMsg{mode}));
        assert(r && r->mode == mode);
    }

    StrokeBeginMsg begin;
    begin.client_ref = 77;
    begin.layer_id = 4;
    begin.params = FullParams();
    begin.color = Color32(10, 20, 30, 200);
    const auto b = DecodeStrokeBegin(Encode(begin));
    assert(b && b->client_ref == 77 && b->layer_id == 4 && SameParams(b->params, begin.params));
    assert(b->color == begin.color && b->params.custom_tip == nullptr);
    assert(b->frame_hashes.empty() && b->params.tip_frames.empty());
    AssertStrict(Encode(begin), DecodeStrokeBegin);
    // F17: hashes dos quadros da ponta animada.
    begin.frame_hashes = {11, 22, 33};
    begin.texture_hash = 44;
    const auto framed = DecodeStrokeBegin(Encode(begin));
    assert(framed && framed->frame_hashes == begin.frame_hashes && framed->texture_hash == 44);
    AssertStrict(Encode(begin), DecodeStrokeBegin);
    begin.frame_hashes.assign(kMaxTipFrames + 1, 7);
    assert(!DecodeStrokeBegin(Encode(begin)));
    begin.frame_hashes.clear();

    StrokePointsMsg points;
    points.client_ref = 77;
    for (int i = 0; i < 50; ++i) {
        points.points.emplace_back(Vec2(10.25 + i, 20.5 - i), 0.5, 0.1, -1.2, i * 16.0);
    }
    const auto pts = DecodeStrokePoints(Encode(points));
    assert(pts && pts->points.size() == 50);
    for (size_t i = 0; i < 50; ++i) {
        const StrokePoint& a = points.points[i];
        const StrokePoint& c = pts->points[i];
        assert(a.pos.x == c.pos.x && a.pos.y == c.pos.y && a.pressure == c.pressure &&
               a.tilt == c.tilt && a.azimuth == c.azimuth && a.timestamp == c.timestamp);
    }
    AssertStrict(Encode(points), DecodeStrokePoints);

    assert(DecodeStrokeEnd(Encode(StrokeEndMsg{77}))->client_ref == 77);

    const CommitMsg commit{123456789ull, 3, 77, CommitKind::Stroke, 4, 9};
    const auto c = DecodeCommit(Encode(commit));
    assert(c && c->seq == commit.seq && c->author == 3 && c->client_ref == 77);
    assert(c->kind == CommitKind::Stroke && c->layer_id == 4 && c->tile_count == 9);
    AssertStrict(Encode(commit), DecodeCommit);

    CommitTileMsg tile;
    tile.seq = 5;
    tile.tx = -2;
    tile.ty = 7;
    tile.version = 42;
    tile.encoding = TileEncoding::Zlib;
    tile.data = {1, 2, 3, 4, 5};
    const auto t = DecodeCommitTile(Encode(tile));
    assert(t && t->tx == -2 && t->ty == 7 && t->version == 42 && t->data == tile.data);
    const Bytes encoded_tile = Encode(tile);
    assert(!DecodeCommitTile(Bytes(encoded_tile.begin(), encoded_tile.end() - 1)).has_value());

    const RejectedMsg rejected{77, RejectedReason::NotAllowed, "camada de Ana"};
    const auto rj = DecodeRejected(Encode(rejected));
    assert(rj && rj->reason == RejectedReason::NotAllowed && rj->detail == rejected.detail);

    const LayerOpRequestMsg req{9, LayerOpKind::Add, "Minha camada", 3};
    const auto rq = DecodeLayerOpRequest(Encode(req));
    assert(rq && rq->name == "Minha camada" && rq->above_layer_id == 3);
    AssertStrict(Encode(req), DecodeLayerOpRequest);

    const LayerOpMsg op{10, 2, 9, LayerOpKind::Add, 12, "Minha camada", 3};
    const auto o = DecodeLayerOp(Encode(op));
    assert(o && o->seq == 10 && o->author == 2 && o->layer_id == 12 && o->name == op.name);
    AssertStrict(Encode(op), DecodeLayerOp);

    LayerOwnersMsg owners;
    owners.owners = {{1, 0}, {5, 2}, {12, 3}};
    const auto ow = DecodeLayerOwners(Encode(owners));
    assert(ow && ow->owners.size() == 3 && ow->owners[2].layer_id == 12 && ow->owners[2].owner == 3);
    AssertStrict(Encode(owners), DecodeLayerOwners);
    assert(DecodeLayerOwner(Encode(LayerOwnerMsg{5, 2}))->owner == 2);
}

static void TestInvalidValuesRejected() {
    std::cout << "[Teste 2] Valores fora de faixa vindos da rede sao recusados..." << std::endl;
    const auto begin_with = [](auto mutate) {
        StrokeBeginMsg m;
        m.params = FullParams();
        mutate(m.params);
        return DecodeStrokeBegin(Encode(m)).has_value();
    };
    assert(begin_with([](BrushParams&) {}));
    assert(!begin_with([](BrushParams& p) { p.size = 0.0; }));
    assert(!begin_with([](BrushParams& p) { p.size = kMaxBrushSizePx * 2; }));
    assert(!begin_with([](BrushParams& p) { p.size = kNaN; }));
    assert(!begin_with([](BrushParams& p) { p.density = 1.5; }));
    assert(!begin_with([](BrushParams& p) { p.hardness = -0.1; }));
    assert(!begin_with([](BrushParams& p) { p.spacing = 0.0; }));
    assert(!begin_with([](BrushParams& p) { p.tip_angle_deg = kNaN; }));
    assert(!begin_with([](BrushParams& p) { p.mode = static_cast<BrushPaintMode>(99); }));
    assert(!begin_with([](BrushParams& p) { p.stabilizer = static_cast<StabilizerLevel>(99); }));
    assert(!begin_with([](BrushParams& p) { p.texture_name = std::string(kMaxResourceNameBytes + 1, 'x'); }));
    assert(!begin_with([](BrushParams& p) { p.scatter = -1.0; }));
    assert(!begin_with([](BrushParams& p) { p.scatter = kMaxScatterDiameters + 1.0; }));
    assert(!begin_with([](BrushParams& p) { p.dab_count = 0; }));
    assert(!begin_with([](BrushParams& p) { p.dab_count = kMaxDabCount + 1; }));
    assert(!begin_with([](BrushParams& p) { p.size_jitter = 1.5; }));
    assert(!begin_with([](BrushParams& p) { p.opacity_jitter = kNaN; }));
    assert(!begin_with([](BrushParams& p) { p.rotation_jitter_deg = kMaxRotationJitterDeg + 1.0; }));
    assert(!begin_with([](BrushParams& p) { p.sketch_line_width = 0.5; }));
    assert(!begin_with([](BrushParams& p) { p.sketch_line_width = kMaxSketchLineWidthPx + 1.0; }));
    assert(!begin_with([](BrushParams& p) { p.sketch_offset = 1.5; }));
    assert(!begin_with([](BrushParams& p) { p.sketch_density = kNaN; }));
    assert(!begin_with([](BrushParams& p) { p.texture_mode = static_cast<BrushTextureMode>(9); }));
    assert(!begin_with([](BrushParams& p) { p.texture_min_strength_ratio = 2.0; }));
    assert(!begin_with([](BrushParams& p) { p.smudge_paint = 2.0; }));
    assert(!begin_with([](BrushParams& p) { p.smudge_tip_mix = 2.0; }));
    assert(!begin_with([](BrushParams& p) { p.ink_charge = 1.5; }));
    assert(!begin_with([](BrushParams& p) { p.ink_charge = kNaN; }));
    assert(!begin_with([](BrushParams& p) { p.bristle_count = -1; }));
    assert(!begin_with([](BrushParams& p) { p.bristle_count = kMaxBristles + 1; }));
    assert(!begin_with([](BrushParams& p) { p.bristle_spread = 1.5; }));
    assert(!begin_with([](BrushParams& p) { p.bristle_width = 0.0; }));
    assert(!begin_with([](BrushParams& p) { p.bristle_width = 1.0; }));
    assert(!begin_with([](BrushParams& p) { p.bristle_tilt = kNaN; }));
    assert(!begin_with([](BrushParams& p) { p.mix_mode = static_cast<ColorMixMode>(9); }));
    assert(!begin_with([](BrushParams& p) { p.airbrush_rate = kMaxAirbrushRate + 1.0; }));
    assert(!begin_with([](BrushParams& p) { p.sensors[0].curve = {{0.5, 0}, {0.25, 1}}; }));   // fora de ordem
    assert(!begin_with([](BrushParams& p) { p.sensors[0].curve = {{0, 2}, {1, 1}}; }));
    assert(!begin_with([](BrushParams& p) { p.sensors[0].curve = {{0, 0}}; }));
    assert(!begin_with([](BrushParams& p) { p.sensors[1].target = static_cast<SensorTarget>(99); }));
    assert(!begin_with([](BrushParams& p) { p.sensors.resize(kMaxSensorLinks + 1); }));

    const auto points_with = [](StrokePoint pt) {
        StrokePointsMsg m;
        m.points.push_back(pt);
        return DecodeStrokePoints(Encode(m)).has_value();
    };
    assert(points_with(StrokePoint(Vec2(1, 1), 0.5)));
    assert(!points_with(StrokePoint(Vec2(kNaN, 1), 0.5)));
    assert(!points_with(StrokePoint(Vec2(1, kMaxCanvasCoord * 2), 0.5)));
    assert(!points_with(StrokePoint(Vec2(1, 1), 1.5)));

    StrokePointsMsg too_many;
    too_many.points.resize(kMaxPointsPerFrame + 1, StrokePoint(Vec2(1, 1), 0.5));
    assert(!DecodeStrokePoints(Encode(too_many)).has_value());

    Bytes bad_mode = Encode(RoomSettingsMsg{RoomMode::Free});
    bad_mode[0] = 9;
    assert(!DecodeRoomSettings(bad_mode).has_value());

    CommitTileMsg empty_with_data;
    empty_with_data.encoding = TileEncoding::Empty;
    empty_with_data.data = {1};
    assert(!DecodeCommitTile(Encode(empty_with_data)).has_value());

    assert(!DecodeLayerOwner(Encode(LayerOwnerMsg{-1, 0})).has_value());
    LayerOwnersMsg huge;
    huge.owners.resize(kMaxOwnedLayers + 1, LayerOwnerMsg{1, 0});
    assert(!DecodeLayerOwners(Encode(huge)).has_value());
}

static void TestTilePayload() {
    std::cout << "[Teste 3] Tiles: ida e volta exata, vazio, e dado corrompido recusado..." << std::endl;
    Tile original;
    for (int y = 0; y < Tile::SIZE; ++y) {
        for (int x = 0; x < Tile::SIZE; ++x) {
            original.Data()[static_cast<size_t>(y) * Tile::SIZE + x] =
                Color32(static_cast<uint8_t>(x), static_cast<uint8_t>(y), static_cast<uint8_t>(x ^ y), 255);
        }
    }
    TileEncoding enc = TileEncoding::Empty;
    Bytes data;
    EncodeTilePayload(&original, enc, data);
    assert(enc == TileEncoding::Zlib && !data.empty() && data.size() < kMaxFramePayload);
    Tile decoded;
    assert(DecodeTilePayload(enc, data, decoded));
    assert(std::equal(original.Data(), original.Data() + Tile::PIXEL_COUNT, decoded.Data()));
    std::cout << "  tile de " << Tile::BYTE_SIZE << " bytes -> " << data.size() << " bytes na rede" << std::endl;

    Tile empty;
    EncodeTilePayload(&empty, enc, data);
    assert(enc == TileEncoding::Empty && data.empty());
    EncodeTilePayload(nullptr, enc, data);
    assert(enc == TileEncoding::Empty);
    Tile cleared = original;
    assert(DecodeTilePayload(TileEncoding::Empty, {}, cleared) && cleared.IsCompletelyTransparent());

    EncodeTilePayload(&original, enc, data);
    Bytes corrupted = data;
    corrupted[corrupted.size() / 2] ^= 0xFF;
    Tile scratch;
    assert(!DecodeTilePayload(enc, corrupted, scratch));
    Bytes truncated(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(data.size() / 2));
    assert(!DecodeTilePayload(enc, truncated, scratch));
}

static void TestFuzz() {
    std::cout << "[Teste 4] Fuzz: bytes aleatorios em todos os decodificadores de edicao..." << std::endl;
    uint32_t state = kFuzzSeed;
    const auto next = [&state]() {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    };
    Tile scratch;
    for (int round = 0; round < kFuzzRounds; ++round) {
        Bytes junk(next() % kFuzzMaxBytes);
        for (uint8_t& byte : junk) {
            byte = static_cast<uint8_t>(next());
        }
        (void)DecodeRoomSettings(junk);
        (void)DecodeStrokeBegin(junk);
        (void)DecodeStrokePoints(junk);
        (void)DecodeStrokeEnd(junk);
        (void)DecodeCommit(junk);
        (void)DecodeCommitTile(junk);
        (void)DecodeRejected(junk);
        (void)DecodeLayerOpRequest(junk);
        (void)DecodeLayerOp(junk);
        (void)DecodeLayerOwner(junk);
        (void)DecodeLayerOwners(junk);
        (void)DecodeTilePayload(TileEncoding::Zlib, junk, scratch);
    }
    std::cout << "  " << kFuzzRounds << " entradas aleatorias sem travar" << std::endl;
}

static void TestCustomTipAndAuthors() {
    std::cout << "[Teste 5] C2b: CustomTipData round-trip, hash e autores..." << std::endl;
    std::vector<uint8_t> mask(8 * 8, 0);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            mask[y * 8 + x] = (x == y || x + y == 7) ? 255 : 40;
        }
    }
    const BrushTipPtr tip = BrushTip::FromMask(8, 8, mask, "estrela");
    assert(tip);

    CustomTipDataMsg tip_msg;
    assert(EncodeBrushTip(*tip, tip_msg));
    assert(tip_msg.tip_hash != 0);
    assert(tip_msg.width == 8 && tip_msg.height == 8);
    assert(tip_msg.name == "estrela");

    const Bytes encoded = Encode(tip_msg);
    AssertStrict(encoded, DecodeCustomTipData);
    const auto decoded_msg = DecodeCustomTipData(encoded);
    assert(decoded_msg && decoded_msg->tip_hash == tip_msg.tip_hash);

    const BrushTipPtr decoded_tip = DecodeBrushTip(*decoded_msg);
    assert(decoded_tip);
    assert(decoded_tip->Width() == 8 && decoded_tip->Height() == 8);
    assert(decoded_tip->Name() == "estrela");
    assert(decoded_tip->Mask() == mask);
    assert(HashBrushTip(*decoded_tip) == tip_msg.tip_hash);

    CustomTipDataMsg tampered = *decoded_msg;
    tampered.tip_hash ^= 1ull;
    assert(!DecodeBrushTip(tampered));

    StrokeBeginMsg sb{99, 3, FullParams(), Color32(1, 2, 3, 255), tip_msg.tip_hash, 7};
    const auto sb_dec = DecodeStrokeBegin(Encode(sb));
    assert(sb_dec && sb_dec->custom_tip_hash == tip_msg.tip_hash && sb_dec->author == 7);
    AssertStrict(Encode(sb), DecodeStrokeBegin);

    StrokePointsMsg sp{99, {StrokePoint(Vec2(1.0, 2.0), 0.5)}, 7};
    const auto sp_dec = DecodeStrokePoints(Encode(sp));
    assert(sp_dec && sp_dec->author == 7);
    AssertStrict(Encode(sp), DecodeStrokePoints);

    StrokeEndMsg se{99, 7};
    const auto se_dec = DecodeStrokeEnd(Encode(se));
    assert(se_dec && se_dec->author == 7);
    AssertStrict(Encode(se), DecodeStrokeEnd);
}

static void TestC4Messages() {
    std::cout << "[Teste 6] C4: DeltaSubmit, UndoRequest, LayerChecksum e ResyncRequest..." << std::endl;
    DeltaSubmitMsg delta;
    delta.client_ref = 11;
    delta.layer_id = 3;
    delta.tiles.push_back({1, 2, 5, TileEncoding::Empty, 0, {}});
    delta.tiles.push_back({0, 0, 0, TileEncoding::Zlib, 0, {1, 2, 3, 4}});
    delta.tiles.push_back({3, 1, 6, TileEncoding::ZlibXor, 0xCAFEF00Du, {5, 6}});
    const auto d_dec = DecodeDeltaSubmit(Encode(delta));
    assert(d_dec && d_dec->client_ref == 11 && d_dec->layer_id == 3 && d_dec->tiles.size() == 3);
    assert(d_dec->tiles[0].base_version == 5 && d_dec->tiles[1].data == Bytes({1, 2, 3, 4}));
    assert(d_dec->tiles[2].encoding == TileEncoding::ZlibXor && d_dec->tiles[2].content_crc == 0xCAFEF00Du);
    AssertStrict(Encode(delta), DecodeDeltaSubmit);
    DeltaSubmitMsg no_pixels = delta;
    no_pixels.tiles[2].data.clear();
    assert(!DecodeDeltaSubmit(Encode(no_pixels)));

    const UndoRequestMsg undo{22, 999};
    const auto u_dec = DecodeUndoRequest(Encode(undo));
    assert(u_dec && u_dec->client_ref == 22 && u_dec->target_seq == 999);
    AssertStrict(Encode(undo), DecodeUndoRequest);

    const LayerChecksumMsg crc{4, 0xDEADBEEFu};
    const auto c_dec = DecodeLayerChecksum(Encode(crc));
    assert(c_dec && c_dec->layer_id == 4 && c_dec->crc32 == 0xDEADBEEFu);
    AssertStrict(Encode(crc), DecodeLayerChecksum);

    const ResyncRequestMsg resync{4};
    const auto r_dec = DecodeResyncRequest(Encode(resync));
    assert(r_dec && r_dec->layer_id == 4);
    AssertStrict(Encode(resync), DecodeResyncRequest);
}

int main(int, char**) {
    TestRoundTrips();
    TestInvalidValuesRejected();
    TestTilePayload();
    TestFuzz();
    TestCustomTipAndAuthors();
    TestC4Messages();
    std::cout << "NetEditProtocol: todos os testes passaram." << std::endl;
    return 0;
}
