// F18 — modo Sketch (ligações do motor "sketch" do Krita/Harmony): a ponta não é carimbada; o traço
// que volta perto de si mesmo ganha ligações entre as passadas; fora do raio, nada; reproduzível
// (I8); round-trip no draw_brushes.json.
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/brush_preset_json.hpp"
#include "../src/brush/brush_tip.hpp"
#include "../src/core/canvas/canvas.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSide = 200;

BrushParams Sketch(double size, double width) {
    BrushParams p;
    p.mode = BrushPaintMode::Color;
    p.size = size;
    p.min_size_ratio = 1.0;
    p.density = 1.0;
    p.spacing = 0.1;
    p.sketch = true;
    p.sketch_line_width = width;
    p.sketch_offset = 0.1;
    return p;
}

// Ida em y = 80 e volta em y = 80 + gap (um "U" deitado): as duas passadas ficam a `gap` px.
std::vector<uint8_t> UStroke(const BrushParams& params, double gap) {
    Canvas canvas(kSide, kSide, 72.0);
    BrushEngine engine;
    engine.SetActiveColor(Color32(0, 0, 0, 255));
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);
    std::vector<Vec2> path;
    for (int i = 0; i <= 30; ++i) path.emplace_back(30.0 + i * 4.0, 80.0);
    for (int i = 0; i <= 30; ++i) path.emplace_back(150.0 - i * 4.0, 80.0 + gap);
    engine.BeginStroke(canvas, StrokePoint(path.front(), 1.0));
    for (std::size_t i = 1; i < path.size(); ++i) {
        engine.UpdateStroke(canvas, StrokePoint(path[i], 1.0, 0.0, 0.0, static_cast<double>(i)));
    }
    while (engine.StepCatchUp(canvas)) {
    }
    engine.EndStroke(canvas);
    std::vector<uint8_t> alpha;
    for (int y = 0; y < kSide; ++y) {
        for (int x = 0; x < kSide; ++x) alpha.push_back(canvas.ActiveLayer()->Grid().GetPixel(x, y).a);
    }
    return alpha;
}

// Pixels pintados na faixa ENTRE as passadas (exclui as linhas das próprias passadas).
int PaintedBetween(const std::vector<uint8_t>& alpha, double gap) {
    int n = 0;
    for (int y = 80 + 4; y <= static_cast<int>(80 + gap) - 4; ++y) {
        for (int x = 50; x <= 130; ++x) n += alpha[static_cast<std::size_t>(y) * kSide + x] > 0 ? 1 : 0;
    }
    return n;
}

void TestWebBetweenPasses() {
    std::cout << "[1] passadas dentro do raio ganham ligações; fora do raio, nada..." << std::endl;
    const std::vector<uint8_t> near = UStroke(Sketch(40.0, 1.0), 14.0);   // raio 20 > 14
    assert(PaintedBetween(near, 14.0) > 50);
    const std::vector<uint8_t> far = UStroke(Sketch(40.0, 1.0), 30.0);    // raio 20 < 30
    assert(PaintedBetween(far, 30.0) == 0);
    BrushParams plain = Sketch(40.0, 1.0);
    plain.sketch = false;
    assert(PaintedBetween(UStroke(plain, 14.0), 14.0) > 0);   // sem Sketch a ponta de 40 px cobre tudo
}

void TestTipIsNotStamped() {
    std::cout << "[2] a ponta não é carimbada: só as linhas finas, perto do traço..." << std::endl;
    BrushParams p = Sketch(60.0, 2.0);
    p.custom_tip = BrushTip::FromMask(8, 8, std::vector<uint8_t>(64, 255));
    const std::vector<uint8_t> alpha = UStroke(p, 60.0);   // passadas longe: só a linha do traço
    // Longe da curva do "U" (x <= 110), cada passada é só a própria linha fina; a ponta 8×8 cheia
    // de 60 px, se fosse carimbada, cobriria ±30 px em volta.
    int painted = 0;
    for (int y = 0; y < kSide; ++y) {
        for (int x = 30; x <= 110; ++x) {
            if (alpha[static_cast<std::size_t>(y) * kSide + x] == 0) continue;
            assert(std::abs(y - 80) <= 3 || std::abs(y - 140) <= 3);
            ++painted;
        }
    }
    assert(painted > 0);
}

void TestDeterministicDensity() {
    std::cout << "[3] densidade < 100% é sorteada e reproduzível..." << std::endl;
    BrushParams half = Sketch(40.0, 1.0);
    half.sketch_density = 0.4;
    const std::vector<uint8_t> a = UStroke(half, 14.0);
    assert(a == UStroke(half, 14.0));
    const int full = PaintedBetween(UStroke(Sketch(40.0, 1.0), 14.0), 14.0);
    const int some = PaintedBetween(a, 14.0);
    assert(some > 0 && some < full);
}

void TestJsonRoundTrip() {
    std::cout << "[4] draw_brushes.json guarda o modo Sketch..." << std::endl;
    BrushPreset preset;
    preset.id = "sketch";
    preset.name = "Chrome";
    preset.params = Sketch(42.0, 4.0);
    preset.params.sketch_density = 0.75;
    preset.params.sketch_magnetify = false;
    preset.params.sketch_link_previous = false;
    const auto path = std::filesystem::temp_directory_path() / "draw_test_sketch_mode.json";
    assert(SaveBrushPresetsJson(path.string(), {preset}));
    std::vector<BrushPreset> loaded;
    assert(LoadBrushPresetsJson(path.string(), loaded) && loaded.size() == 1);
    const BrushParams& q = loaded[0].params;
    assert(q.sketch && q.sketch_line_width == 4.0 && q.sketch_offset == 0.1 && q.sketch_density == 0.75);
    assert(!q.sketch_magnetify && !q.sketch_link_previous);
    std::filesystem::remove(path);
}

} // namespace

int main(int, char**) {
    TestWebBetweenPasses();
    TestTipIsNotStamped();
    TestDeterministicDensity();
    TestJsonRoundTrip();
    std::cout << "[PASS] SketchMode: all 4 checks passed." << std::endl;
    return 0;
}
