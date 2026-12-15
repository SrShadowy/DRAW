// Contorno do traço: configuração compartilhada (core/border_effect.hpp), borda dura e suave,
// cor própria salva no pincel, e nenhuma mudança no traço quando desligada.
#include "brush/brush_engine.hpp"
#include "brush/brush_preset_json.hpp"
#include "core/effects/border_effect.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

const Color32 kBlack(0, 0, 0, 255);
const Color32 kRed(220, 20, 20, 255);

Canvas MakeCanvas(int w = 96, int h = 96) {
    Canvas canvas(w, h, 300.0);
    canvas.AddLayer("Camada 1", LayerType::Raster);
    return canvas;
}

BrushParams DabParams() {
    BrushParams p{};
    p.mode = BrushPaintMode::Color;
    p.size = 20;
    p.spacing = 0.5;
    p.min_size_ratio = 1;
    p.min_density_ratio = 1;
    p.hardness = 1;
    p.density = 1;
    return p;
}

void PaintSingleDab(Canvas& canvas, const BrushParams& params, Color32 color, Vec2 center) {
    BrushEngine engine;
    engine.SetParams(params);
    engine.SetActiveColor(color);
    engine.SetStabilizerLevel(0);
    const StrokePoint start{center, 0.5, 0, 0, 0};
    engine.BeginStroke(canvas, start);
    StrokePoint trigger = start;
    trigger.pos.x += 0.01;
    trigger.timestamp += 1.0;
    engine.UpdateStroke(canvas, trigger);
    engine.EndStroke(canvas);
}

[[nodiscard]] bool SamePixels(const Canvas& a, const Canvas& b) {
    for (int y = 0; y < a.Height(); ++y) {
        for (int x = 0; x < a.Width(); ++x) {
            if (a.ActiveLayer()->Grid().GetPixel(x, y) != b.ActiveLayer()->Grid().GetPixel(x, y)) {
                return false;
            }
        }
    }
    return true;
}

void TestConfig() {
    std::cout << "[Teste 1] Configuração da borda: largura, dureza e cor\n";
    BorderEffect border;
    assert(!border.Enabled());
    assert(border.AlphaAt(2) == 0);

    border.SetEnabled(true);
    border.SetWidthPx(8);
    border.SetHardness(1);
    border.SetOpacity(0.5);
    assert(border.AlphaAt(4) == 0.5);       // zona dura
    assert(border.AlphaAt(8) == 0);         // limite externo
    assert(border.AlphaAt(0) == 0);         // a tinta cobre a borda
    assert(border.AlphaAt(-1) == 0);

    border.SetHardness(0);
    const double near = border.AlphaAt(2);
    const double far = border.AlphaAt(7);
    assert(near > far && far > 0);
    border.SetColor(kRed);
    assert(border.Color() == kRed);
    border.SetWidthPx(100000);
    assert(border.WidthPx() == kMaxBorderWidthPx);
}

void TestDisabledIsIdentical() {
    std::cout << "[Teste 2] Borda desligada: traço bit a bit igual\n";
    const BrushParams plain = DabParams();
    BrushParams with_border = plain;
    with_border.border.SetEnabled(true);
    with_border.border.SetColor(kRed);
    with_border.border.SetWidthPx(4);
    with_border.border.SetEnabled(false);

    Canvas a = MakeCanvas();
    Canvas b = MakeCanvas();
    PaintSingleDab(a, plain, kBlack, Vec2(48, 48));
    PaintSingleDab(b, with_border, kBlack, Vec2(48, 48));
    assert(SamePixels(a, b));
}

void TestHardBorder() {
    std::cout << "[Teste 3] Borda dura: fora da tinta, com a cor do pincel\n";
    BrushParams p = DabParams();
    p.border.SetEnabled(true);
    p.border.SetColor(kRed);
    p.border.SetWidthPx(4);
    p.border.SetHardness(1);

    Canvas canvas = MakeCanvas();
    PaintSingleDab(canvas, p, kBlack, Vec2(48, 48));
    const SparseGrid& grid = canvas.ActiveLayer()->Grid();

    const Color32 center = grid.GetPixel(48, 48);
    assert(center.r == 0 && center.g == 0 && center.b == 0 && center.a == 255);
    const Color32 edge = grid.GetPixel(48, 61);   // raio 10 + 3 de borda
    assert(edge.a > 0);
    assert(edge.r > edge.g && edge.r > edge.b);
    const Color32 outside = grid.GetPixel(48, 68);
    assert(outside.a == 0);
}

void TestSoftBorder() {
    std::cout << "[Teste 4] Borda suave: menos densa na ponta externa\n";
    BrushParams hard = DabParams();
    hard.border.SetEnabled(true);
    hard.border.SetColor(kRed);
    hard.border.SetWidthPx(8);
    hard.border.SetHardness(1);
    BrushParams soft = hard;
    soft.border.SetHardness(0);

    Canvas a = MakeCanvas();
    Canvas b = MakeCanvas();
    PaintSingleDab(a, hard, kBlack, Vec2(48, 48));
    PaintSingleDab(b, soft, kBlack, Vec2(48, 48));
    const Color32 hard_edge = a.ActiveLayer()->Grid().GetPixel(48, 61);
    const Color32 soft_edge = b.ActiveLayer()->Grid().GetPixel(48, 61);
    assert(hard_edge.a > 0);
    assert(soft_edge.a > 0 && soft_edge.a < hard_edge.a);
}

void TestSavedColor() {
    std::cout << "[Teste 5] Cor da borda vai no preset do pincel\n";
    BrushParams p = DabParams();
    p.border.SetEnabled(true);
    p.border.SetColor(kRed);
    p.border.SetWidthPx(6);

    BrushPreset preset;
    preset.id = "contorno";
    preset.name = "Contorno";
    preset.params = p;
    const std::string path = "/tmp/opencode/test_border_preset.json";
    assert(SaveBrushPresetsJson(path, {preset}));
    std::vector<BrushPreset> back;
    assert(LoadBrushPresetsJson(path, back) && back.size() == 1);
    assert(back[0].params.border.Enabled());
    assert(back[0].params.border.Color() == kRed);
    assert(back[0].params.border.WidthPx() == 6);
    std::remove(path.c_str());
}

} // namespace

int main(int, char**) {
    TestConfig();
    TestDisabledIsIdentical();
    TestHardBorder();
    TestSoftBorder();
    TestSavedColor();
    std::cout << "BorderStroke: todos os testes passaram.\n";
    return 0;
}
