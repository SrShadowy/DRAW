// Editor de pincel, bloco 4 — variação de cor (matiz, saturação, brilho) por carimbo ou por traço.
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/color_jitter.hpp"
#include "../src/core/canvas/canvas.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <set>
#include <tuple>
#include <vector>

using namespace Draw;

namespace {

const Color32 kRed(255, 0, 0, 255);
constexpr double kY = 50;

void TestHsv() {
    std::cout << "[1] matiz, saturacao e brilho\n";
    assert(JitterColor(kRed, 0, 0, 0) == kRed);
    assert(JitterColor(kRed, 120, 0, 0) == Color32(0, 255, 0, 255));
    assert(JitterColor(kRed, -120, 0, 0) == Color32(0, 0, 255, 255));   // volta pelo outro lado
    assert(JitterColor(kRed, 0, 0, -1) == Color32(0, 0, 0, 255));
    const Color32 gray = JitterColor(Color32(200, 40, 40, 128), 0, -1, 0);
    assert(gray.r == gray.g && gray.g == gray.b && gray.a == 128);
}

double HueOf(Color32 c) {
    const double r = c.r / 255.0;
    const double g = c.g / 255.0;
    const double b = c.b / 255.0;
    const double hi = std::max({r, g, b});
    const double d = hi - std::min({r, g, b});
    if (d <= 0) return 0;
    double h = (hi == r) ? std::fmod((g - b) / d, 6) : (hi == g) ? (b - r) / d + 2 : (r - g) / d + 4;
    h *= 60;
    return h > 180 ? h - 360 : h;   // em volta do vermelho: [-180, 180]
}

BrushParams Dots(double hue_jitter, bool per_stroke) {
    BrushParams p;
    p.mode = BrushPaintMode::Color;
    p.size = 10;
    p.hardness = 1;
    p.spacing = 3;   // carimbos separados (30 px)
    p.color_hue_jitter_deg = hue_jitter;
    p.color_jitter_per_stroke = per_stroke;
    return p;
}

// Traço horizontal; devolve a cor no centro de cada carimbo (a cada 30 px) e o canvas.
std::vector<Color32> DabCenters(const BrushParams& p, double start_x, Canvas& canvas) {
    BrushEngine engine;
    engine.SetParams(p);
    engine.SetStabilizerLevel(0);
    engine.SetActiveColor(kRed);
    engine.BeginStroke(canvas, StrokePoint(Vec2(start_x, kY), 1.0, 0, 0, 1));
    for (int i = 1; i <= 60; ++i) {
        engine.UpdateStroke(canvas, StrokePoint(Vec2(start_x + i * 4.0, kY), 1.0, 0, 0, 1 + i));
    }
    engine.EndStroke(canvas);
    std::vector<Color32> out;
    for (int k = 0; k < 7; ++k) {
        out.push_back(canvas.GetLayer(0)->Grid().GetPixel(static_cast<int>(start_x) + 30 * k, static_cast<int>(kY)));
    }
    return out;
}

void TestPerDab() {
    std::cout << "[2] por carimbo: cada carimbo uma cor, dentro da faixa\n";
    Canvas canvas(300, 100, 72);
    const auto colors = DabCenters(Dots(60, false), 20, canvas);
    std::set<std::tuple<int, int, int>> distinct;
    for (const Color32& c : colors) {
        assert(c.a == 255);
        assert(std::abs(HueOf(c)) <= 60 + 1);
        distinct.insert({c.r, c.g, c.b});
    }
    assert(distinct.size() >= 4);
    // A forma não muda: o alfa é o mesmo do pincel sem variação.
    Canvas plain(300, 100, 72);
    DabCenters(Dots(0, false), 20, plain);
    for (int x = 0; x < 300; ++x) {
        assert(canvas.GetLayer(0)->Grid().GetPixel(x, static_cast<int>(kY)).a ==
               plain.GetLayer(0)->Grid().GetPixel(x, static_cast<int>(kY)).a);
    }
    Canvas again(300, 100, 72);
    assert(DabCenters(Dots(60, false), 20, again) == colors);   // determinístico
}

void TestPerStroke() {
    std::cout << "[3] por traco: uma cor so no traco; tracos diferentes, cores diferentes\n";
    std::set<std::tuple<int, int, int>> per_stroke_colors;
    for (double start : {20.0, 21.0, 22.0, 23.0}) {
        Canvas canvas(300, 100, 72);
        const auto colors = DabCenters(Dots(90, true), start, canvas);
        for (const Color32& c : colors) {
            assert(c == colors.front());
        }
        per_stroke_colors.insert({colors.front().r, colors.front().g, colors.front().b});
    }
    assert(per_stroke_colors.size() >= 3);
}

void TestWetMode() {
    std::cout << "[4] pincel misturador: a variacao entra como tinta fresca\n";
    BrushParams wet = Dots(120, false);
    wet.mode = BrushPaintMode::Brush;
    Canvas a(300, 100, 72);
    Canvas b(300, 100, 72);
    BrushParams plain = wet;
    plain.color_hue_jitter_deg = 0;
    assert(DabCenters(wet, 20, a) != DabCenters(plain, 20, b));
}

} // namespace

int main(int, char**) {
    TestHsv();
    TestPerDab();
    TestPerStroke();
    TestWetMode();
    std::cout << "OK\n";
    return 0;
}
