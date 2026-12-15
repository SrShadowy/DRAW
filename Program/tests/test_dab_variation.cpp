// F17 — variação de carimbo. Sorteio reproduzível (I8): mesmo traço = mesmos pixels; desligada =
// nenhum efeito; espalhamento sai da faixa do traço; spray multiplica os carimbos; quadros da ponta
// animada são todos usados; round-trip no draw_brushes.json.
#include "../src/brush/brush_dab_variation.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/brush_preset_json.hpp"
#include "../src/brush/brush_tip.hpp"
#include "../src/core/canvas/canvas.hpp"
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>

using namespace Draw;

namespace {

constexpr int kCanvasSide = 200;
constexpr double kPathY = 100.0;

BrushParams Pen(double size) {
    BrushParams p;
    p.mode = BrushPaintMode::Color;
    p.size = size;
    p.density = 1.0;
    p.hardness = 1.0;
    p.spacing = 0.25;
    return p;
}

struct StrokeResult {
    std::vector<uint8_t> alpha;
    std::size_t dabs = 0;
};

// Traço horizontal em y = kPathY; devolve o alfa de cada pixel e o número de carimbos.
StrokeResult Stroke(const BrushParams& params, double start_x = 20.0) {
    Canvas canvas(kCanvasSide, kCanvasSide, 72.0);
    BrushEngine engine;
    engine.SetActiveColor(Color32(0, 0, 0, 255));
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);
    engine.BeginStroke(canvas, StrokePoint(Vec2(start_x, kPathY), 1.0));
    for (int i = 1; i <= 40; ++i) {
        engine.UpdateStroke(canvas, StrokePoint(Vec2(start_x + i * 4.0, kPathY), 1.0, 0.0, 0.0, i));
    }
    while (engine.StepCatchUp(canvas)) {
    }
    StrokeResult r;
    r.dabs = engine.StrokeDabCount();
    engine.EndStroke(canvas);
    const Layer* layer = canvas.ActiveLayer();
    for (int y = 0; y < kCanvasSide; ++y) {
        for (int x = 0; x < kCanvasSide; ++x) {
            r.alpha.push_back(layer->Grid().GetPixel(x, y).a);
        }
    }
    return r;
}

int MaxPaintedDistanceFromPath(const StrokeResult& r) {
    int far = 0;
    for (int y = 0; y < kCanvasSide; ++y) {
        for (int x = 0; x < kCanvasSide; ++x) {
            if (r.alpha[static_cast<std::size_t>(y) * kCanvasSide + x] > 0) {
                far = std::max(far, static_cast<int>(std::fabs(y - kPathY)));
            }
        }
    }
    return far;
}

std::size_t Painted(const StrokeResult& r) {
    std::size_t n = 0;
    for (uint8_t a : r.alpha) n += a > 0 ? 1 : 0;
    return n;
}

void TestRng() {
    std::cout << "[1] SplitMix64 de referência, Unit em [0, 1), semente pelo 1º ponto..." << std::endl;
    DabRng rng(0);
    assert(rng.Next() == 0xE220A8397B1DCDAFull);   // saída publicada do SplitMix64 com estado 0
    DabRng a(StrokeSeed(StrokePoint(Vec2(10.5, 20.25), 0.7)));
    DabRng b(StrokeSeed(StrokePoint(Vec2(10.5, 20.25), 0.7)));
    DabRng c(StrokeSeed(StrokePoint(Vec2(10.5, 20.26), 0.7)));
    bool differs = false;
    for (int i = 0; i < 1000; ++i) {
        const double u = a.Unit();
        assert(u >= 0.0 && u < 1.0 && u == b.Unit());
        differs = differs || (u != c.Unit());
    }
    assert(differs);
}

void TestDrawBounds() {
    std::cout << "[2] limites de cada sorteio; padrão = sem variação; smudge nunca varia..." << std::endl;
    BrushParams p = Pen(20.0);
    assert(!HasDabVariation(p));
    p.scatter = 1.5;
    p.size_jitter = 0.4;
    p.opacity_jitter = 0.6;
    p.rotation_jitter_deg = 90.0;
    p.tip_frames = {BrushTip::FromMask(1, 1, {255}), BrushTip::FromMask(1, 1, {128}),
                    BrushTip::FromMask(1, 1, {0})};
    assert(HasDabVariation(p));
    std::set<std::size_t> frames;
    DabRng rng(42);
    for (int i = 0; i < 2000; ++i) {
        const DabVariation v = DrawDabVariation(rng, p, 20.0);
        assert(std::hypot(v.offset.x, v.offset.y) <= 1.5 * 20.0 + 1e-9);
        assert(v.size_scale >= 0.6 - 1e-12 && v.size_scale <= 1.0);
        assert(v.alpha_scale >= 0.4 - 1e-12 && v.alpha_scale <= 1.0);
        assert(std::fabs(v.angle_rad) <= DegToRad(45.0) + 1e-12);
        frames.insert(v.frame);
    }
    assert(frames.size() == 3);
    p.mode = BrushPaintMode::Smudge;
    assert(!HasDabVariation(p));
    BrushParams spray = Pen(20.0);
    spray.dab_count = kMaxDabCount + 50;
    assert(HasDabVariation(spray) && DabCountOf(spray) == kMaxDabCount);
}

void TestEngineDeterminismAndEffect() {
    std::cout << "[3] motor: mesmo traço = mesmos pixels; variação muda o resultado..." << std::endl;
    const StrokeResult plain = Stroke(Pen(10.0));
    BrushParams varied = Pen(10.0);
    varied.scatter = 2.0;
    varied.size_jitter = 0.5;
    varied.opacity_jitter = 0.5;
    const StrokeResult a = Stroke(varied);
    const StrokeResult b = Stroke(varied);
    assert(a.alpha == b.alpha);                     // I8: reproduzível
    assert(a.alpha != plain.alpha);
    assert(Stroke(varied, 21.0).alpha != a.alpha);   // outra semente, outro sorteio
    // Desligado explicitamente = idêntico ao pincel sem os campos (nenhum efeito colateral).
    BrushParams zeroed = Pen(10.0);
    zeroed.scatter = 0.0;
    zeroed.dab_count = 1;
    assert(Stroke(zeroed).alpha == plain.alpha);
}

void TestScatterAndSpray() {
    std::cout << "[4] espalhamento sai da faixa do traço; spray multiplica os carimbos..." << std::endl;
    const StrokeResult plain = Stroke(Pen(10.0));
    assert(MaxPaintedDistanceFromPath(plain) <= 6);
    BrushParams scattered = Pen(10.0);
    scattered.scatter = 4.0;
    const StrokeResult far = Stroke(scattered);
    assert(MaxPaintedDistanceFromPath(far) > 12);
    assert(MaxPaintedDistanceFromPath(far) <= 4 * 10 + 6);

    BrushParams spray = Pen(10.0);
    spray.dab_count = 3;
    spray.scatter = 1.0;
    const StrokeResult sprayed = Stroke(spray);
    BrushParams single = spray;
    single.dab_count = 1;
    assert(sprayed.dabs == 3 * Stroke(single).dabs);
}

void TestAnimatedTip() {
    std::cout << "[5] ponta animada: os quadros se alternam por carimbo..." << std::endl;
    const int side = 16;
    const auto solid = BrushTip::FromMask(side, side, std::vector<uint8_t>(side * side, 255));
    const auto empty = BrushTip::FromMask(side, side, std::vector<uint8_t>(side * side, 0));
    BrushParams both_solid = Pen(16.0);
    both_solid.spacing = 1.0;
    both_solid.custom_tip = solid;
    both_solid.tip_frames = {solid, solid};
    BrushParams mixed = both_solid;
    mixed.tip_frames = {solid, empty};
    const std::size_t full = Painted(Stroke(both_solid));
    const std::size_t half = Painted(Stroke(mixed));
    assert(half > 0 && half < full);   // alguns carimbos saíram com o quadro vazio, outros não
}

// Bloco 1 do editor: quadros em sequência (corrente: elo A, elo B, ...). Com carimbos sem encostar,
// o quadro cheio e o vazio se alternam exatamente: carimbo par pinta, ímpar não.
void TestSequenceFrames() {
    std::cout << "[5b] quadros em sequencia: A, B, A, B..." << std::endl;
    const int side = 16;
    const auto solid = BrushTip::FromMask(side, side, std::vector<uint8_t>(side * side, 255));
    const auto empty = BrushTip::FromMask(side, side, std::vector<uint8_t>(side * side, 0));
    BrushParams chain = Pen(16.0);
    chain.spacing = 2.0;   // 32 px entre carimbos: nenhum encosta no outro
    chain.custom_tip = solid;
    chain.tip_frames = {solid, empty};
    chain.tip_frame_order = TipFrameOrder::Sequence;
    const StrokeResult r = Stroke(chain);
    for (int k = 0; k < 5; ++k) {
        const int x = 20 + 32 * k;
        const bool inked = r.alpha[static_cast<std::size_t>(kPathY) * kCanvasSide + x] > 0;
        assert(inked == (k % 2 == 0));
    }
    // Mesma sequência no replay (I8): o mesmo traço dá os mesmos pixels.
    assert(Stroke(chain).alpha == r.alpha);
}

void TestJsonRoundTrip() {
    std::cout << "[6] draw_brushes.json guarda a variação e os quadros..." << std::endl;
    BrushPreset preset;
    preset.id = "var";
    preset.name = "Corações";
    preset.params = Pen(30.0);
    preset.params.scatter = 2.5;
    preset.params.dab_count = 3;
    preset.params.size_jitter = 1.0;
    preset.params.opacity_jitter = 0.25;
    preset.params.rotation_jitter_deg = 45.0;
    preset.tip_frame_paths = {"/nao/existe/f1.png", "/nao/existe/f2.png"};
    const auto path = std::filesystem::temp_directory_path() / "draw_test_dab_variation.json";
    assert(SaveBrushPresetsJson(path.string(), {preset}));
    std::vector<BrushPreset> loaded;
    assert(LoadBrushPresetsJson(path.string(), loaded) && loaded.size() == 1);
    const BrushParams& q = loaded[0].params;
    assert(q.scatter == 2.5 && q.dab_count == 3 && q.size_jitter == 1.0);
    assert(q.opacity_jitter == 0.25 && q.rotation_jitter_deg == 45.0);
    assert(loaded[0].tip_frame_paths == preset.tip_frame_paths);
    assert(q.tip_frames.empty());   // arquivos não existem: nada carregado, sem crash
    std::filesystem::remove(path);

    // JSON de antes da F17 (sem os campos) abre sem variação.
    {
        std::ofstream old(path);
        old << R"([{"id": "x", "name": "Antigo", "category": "Custom", "tip_path": "",)"
            << R"( "params": {"mode": 0, "size": 10, "spacing": 0.1}}])";
    }
    loaded.clear();
    assert(LoadBrushPresetsJson(path.string(), loaded) && !HasDabVariation(loaded[0].params));
    std::filesystem::remove(path);
}

} // namespace

int main(int, char**) {
    TestRng();
    TestDrawBounds();
    TestEngineDeterminismAndEffect();
    TestScatterAndSpray();
    TestAnimatedTip();
    TestSequenceFrames();
    TestJsonRoundTrip();
    std::cout << "[PASS] DabVariation: all 6 checks passed." << std::endl;
    return 0;
}
