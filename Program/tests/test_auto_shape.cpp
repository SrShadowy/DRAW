// F26 — forma automática no motor: tempo parado pelos timestamps e reconhecimento das formas a partir
// de traços "à mão" (com tremor determinístico).
#include "../src/brush/stroke_auto_shape_stretch.hpp"
#include "../src/io/user_settings_io.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <iostream>
#include <numbers>
#include <random>
#include <vector>

using namespace Draw;

namespace {

constexpr double kPi = std::numbers::pi;

// Tremor de mão: deslocamento sorteado de até `amp` px (semente fixa: o teste não varia).
std::vector<Vec2> Shake(std::vector<Vec2> pts, double amp, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> d(-amp, amp);
    for (Vec2& p : pts) {
        p = p + Vec2(d(rng), d(rng));
    }
    return pts;
}

std::vector<Vec2> Segment(Vec2 a, Vec2 b, int n) {
    std::vector<Vec2> out;
    for (int i = 0; i <= n; ++i) {
        out.push_back(a + (b - a) * (static_cast<double>(i) / n));
    }
    return out;
}

// Elipse a mão: começa em `start_deg`, dá uma volta (com 5% de sobra, como a mão faz).
std::vector<Vec2> Ellipse(Vec2 c, double a, double b, double rot_deg, double start_deg, int n, bool ccw = true) {
    std::vector<Vec2> out;
    const double rot = rot_deg * kPi / 180;
    const double turn = 2 * kPi * 1.05;
    for (int i = 0; i <= n; ++i) {
        const double t = start_deg * kPi / 180 + (ccw ? 1 : -1) * turn * i / n;
        const double u = a * std::cos(t);
        const double v = b * std::sin(t);
        out.push_back(c + Vec2(u * std::cos(rot) - v * std::sin(rot), u * std::sin(rot) + v * std::cos(rot)));
    }
    return out;
}

std::vector<Vec2> Polygon(const std::vector<Vec2>& corners, int per_side) {
    std::vector<Vec2> out{corners.front()};
    for (size_t i = 0; i < corners.size(); ++i) {
        const auto seg = Segment(corners[i], corners[(i + 1) % corners.size()], per_side);
        out.insert(out.end(), seg.begin() + 1, seg.end());
    }
    return out;
}

std::vector<Vec2> RotatedRect(Vec2 c, double hw, double hh, double rot_deg) {
    const double r = rot_deg * kPi / 180;
    auto at = [&](double u, double v) {
        return c + Vec2(u * std::cos(r) - v * std::sin(r), u * std::sin(r) + v * std::cos(r));
    };
    return {at(-hw, -hh), at(hw, -hh), at(hw, hh), at(-hw, hh)};
}

double Dist(Vec2 a, Vec2 b) {
    return (a - b).Length();
}

// Todos os pontos do caminho a `r` (±tol) de `c`.
bool AllAtRadius(const AutoShape& s, Vec2 c, double r, double tol) {
    for (const Vec2& p : s.path) {
        if (std::abs(Dist(p, c) - r) > tol) {
            return false;
        }
    }
    return true;
}

void TestHeldTail() {
    std::cout << "[1] tempo parado pelos timestamps\n";
    std::vector<StrokePoint> pts;
    for (int i = 0; i < 20; ++i) {
        pts.emplace_back(Vec2(i * 10.0, 0), 1.0, 0, 0, 1000 + i * 8.0);   // chega em (190, 0) em t = 1152
    }
    // Caneta parada tremendo 1 px (a mesa digitalizadora manda eventos parada).
    for (int i = 1; i <= 6; ++i) {
        pts.emplace_back(Vec2(190 + (i % 2), (i % 3) - 1), 1.0, 0, 0, 1152 + i * 50.0);
    }
    const HeldTail tail = FindHeldTail(pts, 1152 + 700, 3);
    assert(tail.begin == 19);
    assert(std::abs(tail.held_ms - 700) < 1e-9);
    // Raio menor que o tremor: a cauda é só o último ponto.
    assert(FindHeldTail(pts, 1152 + 700, 0.5).begin == pts.size() - 1);
    // Sem timestamps (0): não há tempo parado.
    std::vector<StrokePoint> no_time{StrokePoint(Vec2(0, 0), 1.0), StrokePoint(Vec2(5, 0), 1.0)};
    assert(FindHeldTail(no_time, 0, 3).held_ms == 0);
    assert(FindHeldTail({}, 100, 3).held_ms == 0);
}

void TestLines() {
    std::cout << "[2] retas (e encaixe no eixo)\n";
    const AutoShape h = RecognizeAutoShape(Shake(Segment(Vec2(10, 50), Vec2(300, 53), 60), 1.5, 1));
    assert(h.kind == AutoShapeKind::Line);
    assert(std::abs(h.path.back().y - h.path.front().y) < 1e-9);   // quase horizontal: encaixou

    const AutoShape d = RecognizeAutoShape(Shake(Segment(Vec2(0, 0), Vec2(200, 120), 50), 1.5, 2));
    assert(d.kind == AutoShapeKind::Line);
    assert(Dist(d.path.back(), Vec2(200, 120)) < 3);   // diagonal fica diagonal

    const AutoShape v = RecognizeAutoShape(Shake(Segment(Vec2(40, 0), Vec2(42, 250), 50), 1, 3));
    assert(v.kind == AutoShapeKind::Line && v.path.back().x == v.path.front().x);
}

void TestClosedShapes() {
    std::cout << "[3] circulo, elipse, retangulo, quadrado\n";
    const AutoShape c = RecognizeAutoShape(Shake(Ellipse(Vec2(200, 200), 80, 80, 0, 30, 120), 2, 4));
    assert(c.kind == AutoShapeKind::Circle);
    assert(AllAtRadius(c, Vec2(200, 200), 80, 4));
    assert(Dist(c.path.front(), c.path.back()) < 1e-6);               // fechado
    assert(Dist(c.path.front(), Vec2(200, 200) + Vec2(80 * std::cos(kPi / 6), 80 * std::sin(kPi / 6))) < 8);

    const AutoShape e = RecognizeAutoShape(Shake(Ellipse(Vec2(300, 200), 120, 50, 30, 0, 140), 2, 5));
    assert(e.kind == AutoShapeKind::Ellipse);

    const AutoShape r = RecognizeAutoShape(Shake(Polygon(RotatedRect(Vec2(250, 150), 120, 60, 0), 30), 2, 6));
    assert(r.kind == AutoShapeKind::Rectangle);
    for (const Vec2& p : r.path) {   // eixo: cada ponto numa das bordas x = 130/370 ou y = 90/210
        const bool on_edge = std::abs(std::abs(p.x - 250) - 120) < 3 || std::abs(std::abs(p.y - 150) - 60) < 3;
        assert(on_edge);
    }

    const AutoShape s = RecognizeAutoShape(Shake(Polygon(RotatedRect(Vec2(200, 200), 70, 70, 20), 30), 1.5, 7));
    assert(s.kind == AutoShapeKind::Square);
}

// Triângulo à mão: cantos arredondados (o traço corta o canto) e o último lado passa do início.
std::vector<Vec2> HandTriangle(Vec2 a, Vec2 b, Vec2 c, double round_px) {
    std::vector<Vec2> out;
    const Vec2 corners[3] = {a, b, c};
    for (int s = 0; s < 3; ++s) {
        const Vec2 p = corners[s];
        const Vec2 q = corners[(s + 1) % 3];
        const double len = (q - p).Length();
        const Vec2 dir = (q - p) / len;
        const auto seg = Segment(p + dir * round_px, q - dir * round_px, 30);
        out.insert(out.end(), seg.begin(), seg.end());
    }
    const Vec2 dir = (b - a) / (b - a).Length();
    out.push_back(a + dir * (round_px + 6));   // passa um pouco do começo
    return out;
}

// Polígono à mão: cantos arredondados e a ponta final passando um pouco do começo.
std::vector<Vec2> HandPolygon(const std::vector<Vec2>& corners, double round_px) {
    std::vector<Vec2> out;
    const size_t n = corners.size();
    for (size_t s = 0; s < n; ++s) {
        const Vec2 p = corners[s];
        const Vec2 q = corners[(s + 1) % n];
        const Vec2 dir = (q - p) / (q - p).Length();
        const auto seg = Segment(p + dir * round_px, q - dir * round_px, 30);
        out.insert(out.end(), seg.begin(), seg.end());
    }
    const Vec2 dir = (corners[1] - corners[0]) / (corners[1] - corners[0]).Length();
    out.push_back(corners[0] + dir * (round_px + 6));
    return out;
}

bool NearCorner(const AutoShape& s, Vec2 corner, double tol) {
    for (const Vec2& p : s.path) {
        if (Dist(p, corner) < tol) {
            return true;
        }
    }
    return false;
}

void TestTriangles() {
    std::cout << "[3b] triangulos (cantos arredondados, inclinado, retangulo)\n";
    const Vec2 a(100, 300), b(300, 300), c(200, 127);   // quase equilátero, base horizontal
    const AutoShape eq = RecognizeAutoShape(Shake(HandTriangle(a, b, c, 8), 2, 8));
    assert(eq.kind == AutoShapeKind::Triangle);
    for (Vec2 corner : {a, b, c}) {
        assert(NearCorner(eq, corner, 6));   // cantos reconstruídos apesar do arredondado
    }
    assert(Dist(eq.path.front(), eq.path.back()) < 1e-6);

    // Inclinado e obtuso, desenhado no sentido horário.
    const AutoShape ob = RecognizeAutoShape(Shake(HandTriangle(Vec2(50, 50), Vec2(150, 260), Vec2(330, 120), 6), 2, 9));
    assert(ob.kind == AutoShapeKind::Triangle);

    // Triângulo retângulo com catetos nos eixos: não pode virar retângulo.
    const AutoShape rt = RecognizeAutoShape(Shake(HandTriangle(Vec2(50, 50), Vec2(50, 250), Vec2(250, 250), 5), 1.5, 10));
    assert(rt.kind == AutoShapeKind::Triangle);
    assert(NearCorner(rt, Vec2(50, 250), 5));

    // Base quase horizontal (2°) encaixa no eixo.
    const Vec2 tilt_b(300, 300 - 200 * std::tan(2 * kPi / 180));
    const AutoShape snapped = RecognizeAutoShape(HandTriangle(a, tilt_b, c, 0));
    assert(snapped.kind == AutoShapeKind::Triangle);
    bool has_horizontal_side = false;
    for (size_t i = 1; i < snapped.path.size(); ++i) {
        const Vec2 d = snapped.path[i] - snapped.path[i - 1];
        has_horizontal_side = has_horizontal_side || (std::abs(d.y) < 1e-6 && std::abs(d.x) > 0);
    }
    assert(has_horizontal_side);
}

void TestQuadrilaterals() {
    std::cout << "[3c] quadrilateros em perspectiva (paralelogramo, fuga, losango)\n";
    // Paralelogramo inclinado 30°.
    const std::vector<Vec2> para = {Vec2(100, 100), Vec2(260, 100), Vec2(320, 220), Vec2(160, 220)};
    const AutoShape p = RecognizeAutoShape(Shake(HandPolygon(para, 6), 1.5, 11));
    assert(p.kind == AutoShapeKind::Quadrilateral);
    for (Vec2 corner : para) {
        assert(NearCorner(p, corner, 6));
    }
    // Quadrado em perspectiva (lado de cima mais curto).
    const std::vector<Vec2> persp = {Vec2(150, 100), Vec2(250, 100), Vec2(300, 260), Vec2(100, 260)};
    assert(RecognizeAutoShape(Shake(HandPolygon(persp, 5), 1.5, 12)).kind == AutoShapeKind::Quadrilateral);
    // Losango alto, como os rabiscos de caixa em perspectiva.
    const std::vector<Vec2> rhombus = {Vec2(200, 50), Vec2(250, 120), Vec2(200, 300), Vec2(150, 230)};
    assert(RecognizeAutoShape(Shake(HandPolygon(rhombus, 4), 1.5, 13)).kind == AutoShapeKind::Quadrilateral);
    // Retângulo um pouco torto continua retângulo (a forma mais simples ganha).
    const std::vector<Vec2> crooked = {Vec2(100, 100), Vec2(304, 103), Vec2(300, 205), Vec2(98, 200)};
    assert(RecognizeAutoShape(Shake(HandPolygon(crooked, 5), 1.5, 14)).kind == AutoShapeKind::Rectangle);
}

void TestDirection() {
    std::cout << "[4] a forma segue o sentido do traco\n";
    const AutoShape ccw = RecognizeAutoShape(Ellipse(Vec2(0, 0), 60, 60, 0, 0, 90, true));
    const AutoShape cw = RecognizeAutoShape(Ellipse(Vec2(0, 0), 60, 60, 0, 0, 90, false));
    assert(ccw.kind == AutoShapeKind::Circle && cw.kind == AutoShapeKind::Circle);
    assert(ccw.path[1].y > ccw.path[0].y);   // sobe em y (anti-horário no referencial do canvas)
    assert(cw.path[1].y < cw.path[0].y);
}

void TestRejected() {
    std::cout << "[5] o que nao e forma continua traco livre\n";
    std::vector<Vec2> arc;
    for (int i = 0; i <= 60; ++i) {
        arc.emplace_back(100 * std::cos(kPi * i / 60), 100 * std::sin(kPi * i / 60));
    }
    assert(RecognizeAutoShape(arc).kind == AutoShapeKind::None);   // meio círculo aberto

    std::vector<Vec2> zigzag;
    for (int i = 0; i < 20; ++i) {
        zigzag.emplace_back(i * 15.0, (i % 2) * 60.0);
    }
    assert(RecognizeAutoShape(zigzag).kind == AutoShapeKind::None);

    assert(RecognizeAutoShape(Segment(Vec2(0, 0), Vec2(5, 2), 4)).kind == AutoShapeKind::None);   // curto
    assert(RecognizeAutoShape(std::vector<Vec2>{Vec2(1, 1)}).kind == AutoShapeKind::None);

    // Rabisco fechado irregular (estrela): nem elipse nem retângulo.
    std::vector<Vec2> star;
    for (int i = 0; i <= 10; ++i) {
        const double r = (i % 2) ? 40 : 100;
        star.emplace_back(r * std::cos(2 * kPi * i / 10), r * std::sin(2 * kPi * i / 10));
    }
    assert(RecognizeAutoShape(Polygon(star, 10)).kind == AutoShapeKind::None);
}

size_t FileSize(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    return static_cast<size_t>(in.tellg());
}

void TestSettingsChunk() {
    std::cout << "[6] settings.bin: anexo DRAWSHP1\n";
    const std::string path = "/tmp/DRAW/test_auto_shape_settings.bin";
    UserSettings plain;
    plain.coop_nick = "nick";
    plain.palette.recent_colors = {Color32(1, 2, 3, 255)};
    assert(UserSettingsIO::Save(path, plain));
    const size_t plain_size = FileSize(path);   // padrão: nenhum byte a mais

    UserSettings custom = plain;
    custom.auto_shape.enabled = false;
    custom.auto_shape.hold_ms = 900;
    assert(UserSettingsIO::Save(path, custom));
    assert(FileSize(path) > plain_size);
    UserSettings back;
    assert(UserSettingsIO::Load(path, back));
    assert(back.auto_shape == custom.auto_shape);
    assert(back.palette.recent_colors == custom.palette.recent_colors && back.coop_nick == "nick");

    // Fora da faixa é preso; CRC estragado = padrão, sem perder o resto.
    custom.auto_shape.hold_ms = 50;
    assert(UserSettingsIO::Save(path, custom));
    assert(UserSettingsIO::Load(path, back) && back.auto_shape.hold_ms == kMinAutoShapeHoldMs);
    std::string bytes;
    {
        std::ifstream in(path, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    bytes[bytes.size() - 6] ^= 0x5A;   // dentro do anexo (antes do CRC)
    std::ofstream(path, std::ios::binary | std::ios::trunc) << bytes;
    assert(UserSettingsIO::Load(path, back));
    assert(back.auto_shape == AutoShapeSettings{} && back.coop_nick == "nick");
    std::remove(path.c_str());
}

double Dot2(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }

// Metade do tamanho e meio do caminho na direção `axis`.
std::pair<double, double> Extent(const std::vector<Vec2>& path, Vec2 axis) {
    double low = Dot2(path.front(), axis);
    double high = low;
    for (const Vec2 p : path) {
        low = std::min(low, Dot2(p, axis));
        high = std::max(high, Dot2(p, axis));
    }
    return {(high - low) / 2, (high + low) / 2};
}

// Uma volta exata de elipse, como a que o reconhecimento devolve.
std::vector<Vec2> Lap(double a, double b) {
    std::vector<Vec2> out;
    for (int i = 0; i <= 200; ++i) {
        out.emplace_back(a * std::cos(2 * kPi * i / 200), b * std::sin(2 * kPi * i / 200));
    }
    return out;
}

// F26b: cada forma, puxada para os quatro lados da TELA, com a folha reta, girada e espelhada.
void TestStretch() {
    std::cout << "[esticar] pelo centro, no eixo puxado, com a folha girada e espelhada\n";
    const Vec2 center(300, 260);
    const std::vector<std::pair<AutoShapeKind, std::vector<Vec2>>> shapes = {
        {AutoShapeKind::Rectangle, {{-90, -50}, {90, -50}, {90, 50}, {-90, 50}, {-90, -50}}},
        {AutoShapeKind::Square, {{-70, -70}, {70, -70}, {70, 70}, {-70, 70}, {-70, -70}}},
        {AutoShapeKind::Triangle, {{0, -80}, {90, 70}, {-90, 70}, {0, -80}}},
        {AutoShapeKind::Quadrilateral, {{-60, -70}, {80, -50}, {100, 60}, {-90, 70}, {-60, -70}}},
        {AutoShapeKind::Ellipse, Lap(110, 60)},
        {AutoShapeKind::Circle, Lap(80, 80)},
    };
    constexpr double kPull = 25;
    for (const double turn_deg : {0.0, 35.0, 90.0, 200.0}) {
        for (const bool mirrored : {false, true}) {
            const double turn = turn_deg * kPi / 180;
            const auto to_canvas = [&](Vec2 screen) {
                const double x = mirrored ? -screen.x : screen.x;
                return Vec2(x * std::cos(turn) - screen.y * std::sin(turn), x * std::sin(turn) + screen.y * std::cos(turn));
            };
            for (const auto& [kind, outline] : shapes) {
                AutoShape shape;
                shape.kind = kind;
                for (const Vec2 p : outline) {
                    shape.path.push_back(center + to_canvas(p));   // alinhada com a tela
                }
                for (const Vec2 side : {Vec2(1, 0), Vec2(-1, 0), Vec2(0, 1), Vec2(0, -1)}) {
                    const Vec2 pull = to_canvas(side);
                    const Vec2 across = to_canvas(Vec2(side.y, side.x));
                    AutoShapeStretch stretch;
                    stretch.grab = center + pull * 60;
                    stretch.to = stretch.grab + pull * kPull;
                    stretch.screen_right = to_canvas({1, 0});
                    stretch.screen_up = to_canvas({0, -1});
                    const AutoShape out = StretchAutoShape(shape, stretch);
                    const auto [before, middle] = Extent(shape.path, pull);
                    const auto [after, new_middle] = Extent(out.path, pull);
                    const auto [other_before, other_middle] = Extent(shape.path, across);
                    const auto [other_after, other_new_middle] = Extent(out.path, across);
                    assert(std::abs(after - before - kPull) < 0.2 && std::abs(new_middle - middle) < 0.2);
                    assert(std::abs(other_after - other_before) < 0.2 && std::abs(other_new_middle - other_middle) < 0.2);
                    for (size_t i = 1; i < out.path.size(); ++i) {
                        assert((out.path[i] - out.path[i - 1]).Length() < 2.001);
                    }
                    stretch.keep_proportion = true;
                    const AutoShape even = StretchAutoShape(shape, stretch);
                    assert(even.kind == kind);
                    assert(std::abs(Extent(even.path, across).first / other_before - after / before) < 0.01);
                    stretch.keep_proportion = false;
                    stretch.to = stretch.grab - pull * 1000;   // passar do centro não vira do avesso
                    assert(Extent(StretchAutoShape(shape, stretch).path, pull).first <= 1.01);
                }
            }
        }
    }

    // Retângulo inclinado em relação à tela: continua com cantos retos.
    AutoShape tilted;
    tilted.kind = AutoShapeKind::Rectangle;
    const auto lean = [&](Vec2 p) {
        const double a = 20 * kPi / 180;
        return center + Vec2(p.x * std::cos(a) - p.y * std::sin(a), p.x * std::sin(a) + p.y * std::cos(a));
    };
    for (const Vec2 p : {Vec2(-90, -50), Vec2(90, -50), Vec2(90, 50), Vec2(-90, 50), Vec2(-90, -50)}) {
        tilted.path.push_back(lean(p));
    }
    const AutoShapeStretch corner{lean({90, 50}), lean({120, 90}), {1, 0}, {0, -1}, false};
    const AutoShape bigger = StretchAutoShape(tilted, corner);
    double nearest = 1000;
    for (const Vec2 p : bigger.path) {
        nearest = std::min(nearest, (p - lean({120, 90})).Length());
    }
    assert(nearest < 0.01);   // o canto pego segue a caneta

    AutoShape line;
    line.kind = AutoShapeKind::Line;
    line.path = {{10, 10}, {110, 10}};
    AutoShape longer = StretchAutoShape(line, {{112, 10}, {132, 60}, {1, 0}, {0, -1}, false});
    assert((longer.path.front() - Vec2(10, 10)).Length() < 1e-9 && (longer.path.back() - Vec2(130, 60)).Length() < 1e-9);
    longer = StretchAutoShape(line, {{110, 10}, {110, 105}, {1, 0}, {0, -1}, true});   // ~43,5° vira 45°
    const Vec2 reach = longer.path.back() - longer.path.front();
    assert(std::abs(reach.x - reach.y) < 1e-6);
}

} // namespace

int main(int, char**) {
    TestHeldTail();
    TestLines();
    TestClosedShapes();
    TestTriangles();
    TestQuadrilaterals();
    TestDirection();
    TestRejected();
    TestSettingsChunk();
    TestStretch();
    std::cout << "OK\n";
    return 0;
}
