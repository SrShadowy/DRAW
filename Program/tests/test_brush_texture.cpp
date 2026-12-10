// F19 — textura de padrão e airbrush no motor. Textura presa ao canvas (repete), modos multiplicar e
// subtrair, força pela pressão; airbrush pelo tempo do EVENTO (reproduzível, sem relógio); JSON.
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/brush_preset_json.hpp"
#include "../src/brush/brush_tip.hpp"
#include "../src/core/canvas.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSide = 128;

// Listras verticais de 4 px: colunas 0..3 cheias (255), 4..7 vazias (0), repetindo.
std::shared_ptr<BrushTip> Stripes() {
    std::vector<uint8_t> mask(8 * 8);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) mask[static_cast<std::size_t>(y) * 8 + x] = x < 4 ? 255 : 0;
    }
    return BrushTip::FromMask(8, 8, mask);
}

BrushParams Pen() {
    BrushParams p;
    p.mode = BrushPaintMode::Color;
    p.size = 30.0;
    p.density = 1.0;
    p.hardness = 1.0;
    p.spacing = 0.1;
    return p;
}

struct Result {
    std::vector<uint8_t> alpha;
    std::size_t dabs = 0;
};

Result Stroke(const BrushParams& params, const std::vector<StrokePoint>& points) {
    Canvas canvas(kSide, kSide, 72.0);
    BrushEngine engine;
    engine.SetActiveColor(Color32(0, 0, 0, 255));
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);
    engine.BeginStroke(canvas, points.front());
    for (std::size_t i = 1; i < points.size(); ++i) engine.UpdateStroke(canvas, points[i]);
    while (engine.StepCatchUp(canvas)) {
    }
    Result r;
    r.dabs = engine.StrokeDabCount();
    engine.EndStroke(canvas);
    for (int y = 0; y < kSide; ++y) {
        for (int x = 0; x < kSide; ++x) r.alpha.push_back(canvas.ActiveLayer()->Grid().GetPixel(x, y).a);
    }
    return r;
}

std::vector<StrokePoint> Horizontal(double pressure) {
    std::vector<StrokePoint> pts;
    for (int i = 0; i <= 20; ++i) pts.emplace_back(Vec2(20.0 + i * 4.0, 64.0), pressure, 0.0, 0.0, i * 10.0);
    return pts;
}

uint8_t At(const Result& r, int x, int y) { return r.alpha[static_cast<std::size_t>(y) * kSide + x]; }

void TestMultiplyIsCanvasAligned() {
    std::cout << "[1] multiplicar: textura presa ao canvas, colunas vazias ficam vazias..." << std::endl;
    BrushParams p = Pen();
    p.texture = Stripes();
    p.texture_strength = 1.0;
    const Result r = Stroke(p, Horizontal(1.0));
    int painted_full = 0;
    for (int x = 40; x < 80; ++x) {
        const bool empty_column = (x % 8) >= 4;
        if (empty_column) {
            assert(At(r, x, 64) == 0);
        } else {
            painted_full += At(r, x, 64) > 200 ? 1 : 0;
        }
    }
    assert(painted_full >= 15);
    // Sem textura (nula), o mesmo traço pinta as colunas todas.
    const Result plain = Stroke(Pen(), Horizontal(1.0));
    for (int x = 40; x < 80; ++x) assert(At(plain, x, 64) > 200);
}

void TestSubtractFollowsPressure() {
    std::cout << "[2] subtrair com força pela pressão: sem pressão nada, pressão cheia = textura..." << std::endl;
    BrushParams p = Pen();
    p.texture = Stripes();
    p.texture_mode = BrushTextureMode::Subtract;
    p.texture_strength = 1.0;
    p.texture_min_strength_ratio = 0.0;
    p.min_density_ratio = 1.0;   // a opacidade não muda com a pressão: só a textura
    const Result light = Stroke(p, Horizontal(0.0));
    for (uint8_t a : light.alpha) assert(a == 0);
    const Result full = Stroke(p, Horizontal(1.0));
    // Subtrair com força 1: forma − textura. Coluna com textura 255 (cheia) zera; a vazia (0) pinta.
    assert(At(full, 44, 64) > 200 && At(full, 42, 64) == 0);
}

void TestAirbrushByEventTime() {
    std::cout << "[3] airbrush: caneta parada carimba pelo tempo do evento, reproduzível..." << std::endl;
    std::vector<StrokePoint> still;
    for (int i = 0; i <= 100; ++i) still.emplace_back(Vec2(64.0, 64.0), 1.0, 0.0, 0.0, i * 10.0);   // 1 s
    BrushParams p = Pen();
    const std::size_t without = Stroke(p, still).dabs;
    p.airbrush = true;
    p.airbrush_rate = 50.0;
    const Result a = Stroke(p, still);
    assert(a.dabs >= without + 48 && a.dabs <= without + 51);   // ~50 carimbos em 1 s
    assert(Stroke(p, still).alpha == a.alpha);
    // Mesmo traço, mas sem tempo (timestamps zerados, como um replay antigo): sem airbrush extra.
    std::vector<StrokePoint> timeless = still;
    for (StrokePoint& pt : timeless) pt.timestamp = 0.0;
    assert(Stroke(p, timeless).dabs == without);
}

void TestJsonRoundTrip() {
    std::cout << "[4] draw_brushes.json guarda textura e airbrush..." << std::endl;
    BrushPreset preset;
    preset.id = "tex";
    preset.name = "Retícula";
    preset.params = Pen();
    preset.params.texture_mode = BrushTextureMode::Subtract;
    preset.params.texture_strength = 0.8;
    preset.params.texture_min_strength_ratio = 0.25;
    preset.params.airbrush = true;
    preset.params.airbrush_rate = 261.0;
    preset.texture_path = "/nao/existe/textura.png";
    const auto path = std::filesystem::temp_directory_path() / "draw_test_brush_texture.json";
    assert(SaveBrushPresetsJson(path.string(), {preset}));
    std::vector<BrushPreset> loaded;
    assert(LoadBrushPresetsJson(path.string(), loaded) && loaded.size() == 1);
    const BrushParams& q = loaded[0].params;
    assert(q.texture_mode == BrushTextureMode::Subtract && q.texture_strength == 0.8);
    assert(q.texture_min_strength_ratio == 0.25 && q.airbrush && q.airbrush_rate == 261.0);
    assert(loaded[0].texture_path == preset.texture_path && !q.texture);   // arquivo ausente: sem crash
    std::filesystem::remove(path);
}

} // namespace

int main(int, char**) {
    TestMultiplyIsCanvasAligned();
    TestSubtractFollowsPressure();
    TestAirbrushByEventTime();
    TestJsonRoundTrip();
    std::cout << "[PASS] BrushTexture: all 4 checks passed." << std::endl;
    return 0;
}
