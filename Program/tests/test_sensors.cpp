// Editor de pincel, bloco 5 (F21e) — sensores com curva: cada entrada do traço (pressão, inclinação,
// velocidade, distância, direção, sorteio) mexe num alvo do carimbo por uma curva.
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/brush_preset_json.hpp"
#include "../src/brush/brush_sensors.hpp"
#include "../src/brush/brush_tip.hpp"
#include "../src/core/canvas/canvas.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <numbers>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kW = 400;
constexpr int kH = 120;
constexpr double kY = 60;

SensorLink Link(SensorTarget target, SensorInput input, std::vector<CurvePoint> curve) {
    return SensorLink{target, input, std::move(curve)};
}

void TestCurve() {
    std::cout << "[1] curva, combinacao e validacao\n";
    const std::vector<CurvePoint> ramp{{0, 0}, {1, 1}};
    assert(EvaluateCurve(ramp, 0.25) == 0.25 && EvaluateCurve(ramp, -1) == 0 && EvaluateCurve(ramp, 2) == 1);
    const std::vector<CurvePoint> tent{{0, 0}, {0.5, 1}, {1, 0}};
    assert(EvaluateCurve(tent, 0.25) == 0.5 && EvaluateCurve(tent, 0.5) == 1 && EvaluateCurve(tent, 0.75) == 0.5);
    const std::vector<CurvePoint> inner{{0.25, 0.5}, {0.75, 1}};
    assert(EvaluateCurve(inner, 0) == 0.5 && EvaluateCurve(inner, 1) == 1);   // fora: valor da ponta
    const std::vector<CurvePoint> step{{0, 0}, {0.5, 0}, {0.5, 1}, {1, 1}};
    assert(EvaluateCurve(step, 0.25) == 0 && EvaluateCurve(step, 0.75) == 1);

    SensorInputs in;
    in.pressure = 0.5;
    in.direction = 0.25;
    const SensorFactors f = EvaluateSensors({Link(SensorTarget::Size, SensorInput::Pressure, ramp),
                                             Link(SensorTarget::Size, SensorInput::Pressure, ramp),
                                             Link(SensorTarget::Rotation, SensorInput::Direction, ramp),
                                             Link(SensorTarget::Rotation, SensorInput::Direction, ramp)},
                                            in);
    assert(f.size == 0.25 && f.rotation_deg == 180 && f.opacity == 1 && f.hue_deg == 0);

    assert(IsValidSensorList({}) && IsValidSensorList({Link(SensorTarget::Hue, SensorInput::Random, step)}));
    assert(!IsValidSensorList({Link(SensorTarget::Size, SensorInput::Pressure, {{0, 0}})}));
    assert(!IsValidSensorList({Link(SensorTarget::Size, SensorInput::Pressure, {{1, 0}, {0, 1}})}));
    assert(!IsValidSensorList({Link(SensorTarget::Size, SensorInput::Pressure, {{0, 0}, {1, NAN}})}));
    assert(!IsValidSensorList({Link(static_cast<SensorTarget>(42), SensorInput::Pressure, ramp)}));
    assert(!IsValidSensorList(std::vector<SensorLink>(kMaxSensorLinks + 1)));
}

BrushParams Round(double size = 16) {
    BrushParams p;
    p.mode = BrushPaintMode::Color;
    p.size = size;
    p.min_size_ratio = 1;   // a pressão do pincel não mexe no tamanho: só o sensor
    p.min_density_ratio = 1;
    p.hardness = 1;
    return p;
}

struct Stroke {
    Vec2 from{20, kY};
    Vec2 to{360, kY};
    int steps = 85;
    double pressure = 1;
    double tilt = 0;
    double ms_per_step = 16;
};

void Paint(Canvas& canvas, const BrushParams& p, const Stroke& s, Color32 color = Color32(255, 0, 0, 255)) {
    BrushEngine engine;
    engine.SetParams(p);
    engine.SetStabilizerLevel(0);
    engine.SetActiveColor(color);
    engine.BeginStroke(canvas, StrokePoint(s.from, s.pressure, s.tilt, 0, 1));
    for (int i = 1; i <= s.steps; ++i) {
        const Vec2 at = s.from + (s.to - s.from) * (static_cast<double>(i) / s.steps);
        engine.UpdateStroke(canvas, StrokePoint(at, s.pressure, s.tilt, 0, 1 + i * s.ms_per_step));
    }
    engine.EndStroke(canvas);
}

uint64_t Hash(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ull;
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            const Color32 c = canvas.GetLayer(0)->Grid().GetPixel(x, y);
            h = (h ^ ((uint32_t(c.r) << 24) | (uint32_t(c.g) << 16) | (uint32_t(c.b) << 8) | c.a)) * 1099511628211ull;
        }
    }
    return h;
}

uint64_t HashOf(const BrushParams& p, const Stroke& s = Stroke{}) {
    Canvas canvas(kW, kH, 72);
    Paint(canvas, p, s);
    return Hash(canvas);
}

// Altura da tinta (alfa > 0) na coluna x.
int Thickness(const Canvas& canvas, int x) {
    int n = 0;
    for (int y = 0; y < kH; ++y) {
        n += canvas.GetLayer(0)->Grid().GetPixel(x, y).a > 0 ? 1 : 0;
    }
    return n;
}

int ThicknessOf(const BrushParams& p, const Stroke& s, int x = 190) {
    Canvas canvas(kW, kH, 72);
    Paint(canvas, p, s);
    return Thickness(canvas, x);
}

void TestNeutral() {
    std::cout << "[2] sem sensores = o de antes; curva neutra (y = 1) tambem\n";
    BrushParams plain = Round();
    plain.scatter = 1;          // com variação (o sorteio dos carimbos não pode mudar)
    plain.size_jitter = 0.5;
    const uint64_t before = HashOf(plain);
    BrushParams neutral = plain;
    for (int t = 0; t <= kMaxSensorTarget; ++t) {
        if (t == static_cast<int>(SensorTarget::Rotation) || t == static_cast<int>(SensorTarget::Hue)) {
            neutral.sensors.push_back(Link(static_cast<SensorTarget>(t), SensorInput::Random, {{0, 0}, {1, 0}}));
        } else {
            neutral.sensors.push_back(Link(static_cast<SensorTarget>(t), SensorInput::Random, {{0, 1}, {1, 1}}));
        }
    }
    assert(HashOf(neutral) == before);
}

void TestPressureAndTilt() {
    std::cout << "[3] pressao e inclinacao no tamanho\n";
    BrushParams p = Round(32);
    p.sensors = {Link(SensorTarget::Size, SensorInput::Pressure, {{0, 0}, {1, 1}})};
    Stroke light;
    light.pressure = 0.25;
    Stroke full;
    const int thin = ThicknessOf(p, light);
    const int thick = ThicknessOf(p, full);
    assert(std::abs(thick - 32) <= 2 && std::abs(thin - 8) <= 2);

    BrushParams tilt = Round(32);
    tilt.sensors = {Link(SensorTarget::Size, SensorInput::Tilt, {{0, 1}, {1, 0.25}})};
    Stroke lying;
    lying.tilt = std::numbers::pi / 2;
    assert(std::abs(ThicknessOf(tilt, full) - 32) <= 2 && std::abs(ThicknessOf(tilt, lying) - 8) <= 2);
}

void TestSpeed() {
    std::cout << "[4] velocidade (pelo tempo dos eventos): rapido = fino\n";
    BrushParams p = Round(32);
    p.sensors = {Link(SensorTarget::Size, SensorInput::Speed, {{0, 1}, {1, 0.25}})};
    Stroke slow;
    slow.ms_per_step = 400;   // 4 px a cada 400 ms
    Stroke fast;
    fast.ms_per_step = 0.5;   // 8 px/ms: velocidade cheia
    const int wide = ThicknessOf(p, slow);
    const int narrow = ThicknessOf(p, fast);
    assert(wide >= 30 && std::abs(narrow - 8) <= 2);
}

void TestDistance() {
    std::cout << "[5] distancia: some depois de 20 diametros\n";
    BrushParams p = Round(10);
    p.sensors = {Link(SensorTarget::Opacity, SensorInput::Distance, {{0, 1}, {1, 0}})};
    Canvas canvas(kW, kH, 72);
    Paint(canvas, p, Stroke{});
    assert(Thickness(canvas, 30) > 0);
    assert(Thickness(canvas, 20 + 200 + 8) == 0 && Thickness(canvas, 300) == 0);   // 200 px = 20 × 10
}

void TestDirectionHue() {
    std::cout << "[6] direcao no matiz: para a direita vermelho, para a esquerda ciano\n";
    BrushParams p = Round(16);
    p.sensors = {Link(SensorTarget::Hue, SensorInput::Direction, {{0, 0}, {1, 1}})};
    Canvas right(kW, kH, 72);
    Paint(right, p, Stroke{});
    assert(right.GetLayer(0)->Grid().GetPixel(190, static_cast<int>(kY)) == Color32(255, 0, 0, 255));
    Stroke back;
    back.from = Vec2(360, kY);
    back.to = Vec2(20, kY);
    Canvas left(kW, kH, 72);
    Paint(left, p, back);
    assert(left.GetLayer(0)->Grid().GetPixel(190, static_cast<int>(kY)) == Color32(0, 255, 255, 255));
}

void TestRandomAndRotation() {
    std::cout << "[7] sorteio: deterministico, nao embaralha os carimbos; rotacao gira a ponta\n";
    BrushParams p = Round(24);
    p.spacing = 2;
    p.sensors = {Link(SensorTarget::Size, SensorInput::Random, {{0, 0.25}, {1, 1}})};
    const uint64_t a = HashOf(p);
    assert(a == HashOf(p) && a != HashOf(Round(24)));
    // O sorteio dos sensores é outro gerador: o espalhamento (sorteado por carimbo) cai igual.
    BrushParams scattered = Round(4);
    scattered.scatter = 3;
    scattered.spacing = 8;
    BrushParams scattered_hue = scattered;
    scattered_hue.sensors = {Link(SensorTarget::Hue, SensorInput::Random, {{0, 0}, {1, 1}})};
    Canvas c1(kW, kH, 72);
    Canvas c2(kW, kH, 72);
    Paint(c1, scattered, Stroke{});
    Paint(c2, scattered_hue, Stroke{});
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            assert(c1.GetLayer(0)->Grid().GetPixel(x, y).a == c2.GetLayer(0)->Grid().GetPixel(x, y).a);
        }
    }
    assert(Hash(c1) != Hash(c2));

    // Rotação: ponta de barra deitada (custom tip) girada 90° fica em pé.
    std::vector<uint8_t> bar(32 * 32, 0);
    for (int y = 12; y < 20; ++y) {
        for (int x = 0; x < 32; ++x) {
            bar[static_cast<size_t>(y) * 32 + x] = 255;
        }
    }
    BrushParams flat = Round(32);
    flat.custom_tip = BrushTip::FromMask(32, 32, bar, "barra");
    BrushParams turned = flat;
    turned.sensors = {Link(SensorTarget::Rotation, SensorInput::Pressure, {{0, 0.25}, {1, 0.25}})};
    Stroke dot;
    dot.steps = 0;
    dot.from = Vec2(190, kY);
    Canvas lying(kW, kH, 72);
    Paint(lying, flat, dot);
    Canvas standing(kW, kH, 72);
    Paint(standing, turned, dot);
    assert(Thickness(lying, 190) <= 10 && Thickness(standing, 190) >= 28);
}

std::string ReadAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void TestJson() {
    std::cout << "[8] JSON: ida e volta exata; sem sensores, nada a mais; invalido = sem sensores\n";
    const std::string path = "/tmp/opencode/test_sensors.json";
    BrushPreset plain;
    plain.id = "sem";
    BrushPreset with;
    with.id = "com";
    with.params.sensors = {Link(SensorTarget::Opacity, SensorInput::Speed, {{0, 1}, {0.3, 0.7}, {1, 0.1}}),
                           Link(SensorTarget::TextureStrength, SensorInput::Tilt, {{0, 0}, {1, 1}})};
    assert(SaveBrushPresetsJson(path, {plain}));
    assert(ReadAll(path).find("sensors") == std::string::npos);
    assert(SaveBrushPresetsJson(path, {plain, with}));
    std::vector<BrushPreset> back;
    assert(LoadBrushPresetsJson(path, back) && back.size() == 2);
    assert(back[0].params.sensors.empty() && back[1].params.sensors == with.params.sensors);

    std::ofstream(path, std::ios::trunc)
        << R"([{"id": "x", "sensors": [{"target": 0, "input": 0, "curve": [[0, 0], [1, 3]]}], "params": {}}])";
    back.clear();
    assert(LoadBrushPresetsJson(path, back) && back.size() == 1 && back[0].params.sensors.empty());
    std::remove(path.c_str());
}

} // namespace

int main(int, char**) {
    TestCurve();
    TestNeutral();
    TestPressureAndTilt();
    TestSpeed();
    TestDistance();
    TestDirectionHue();
    TestRandomAndRotation();
    TestJson();
    std::cout << "OK\n";
    return 0;
}
