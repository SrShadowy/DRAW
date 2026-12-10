#include "stroke_auto_shape.hpp"
#include "stroke_auto_shape_detail.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Draw {

namespace {

using namespace AutoShapeDetail;

// Tolerâncias em porcentagem (inteiros: sem literal fracionário solto).
constexpr double kLineDeviationPercent = 6;     // desvio máximo da corda, em % do comprimento dela
constexpr double kLineMinChordPercent = 50;     // corda mínima, em % do caminho (senão é curva)
constexpr double kClosedGapPercent = 25;        // fim a até isto do início (% do caminho) = fechado
constexpr double kShapeMaxErrorPercent = 10;    // erro médio máximo, em % do tamanho (√(a·b) da caixa)
// O quadrilátero livre (perspectiva) só ganha do retângulo/triângulo/elipse se errar isto a menos (% do
// tamanho): um retângulo também cabe num quadrilátero, e a forma mais simples deve vencer o empate.
constexpr double kSimplerShapeMarginPercent = 3;
// Quadrilátero com todos os cantos a até isto (graus) do reto é um retângulo tremido: o retângulo ganha.
constexpr double kNearRightAngleDeg = 10;
constexpr double kRightAngleDeg = 90;
constexpr double kRoundRatioPercent = 85;       // lados (ou raios) a até isto um do outro = iguais
constexpr double kLineMinDeviationPx = 2;       // folga mínima da reta (traço curto treme)
constexpr double kMinShapeLengthPx = 12;        // caminho mais curto que isto não vira forma
constexpr double kMinShapeRadiusPx = 3;         // forma fechada mais fina que isto não vira forma
constexpr int kResampleCount = 128;             // pontos por caminho na análise
constexpr int kBoxAngleSteps = 90;              // caixa de menor área: 1 grau por passo
constexpr int kMinEllipseSegments = 24;

double PathLength(std::span<const Vec2> path) noexcept {
    double length = 0;
    for (size_t i = 1; i < path.size(); ++i) {
        length += (path[i] - path[i - 1]).Length();
    }
    return length;
}

// Pontos igualmente espaçados pelo comprimento (a densidade de eventos não pesa na análise).
std::vector<Vec2> Resample(std::span<const Vec2> path, double length) {
    std::vector<Vec2> out;
    out.reserve(kResampleCount + 1);
    const double step = length / kResampleCount;
    out.push_back(path.front());
    double walked = 0;
    double next = step;
    for (size_t i = 1; i < path.size() && static_cast<int>(out.size()) < kResampleCount; ++i) {
        const Vec2 a = path[i - 1];
        const double seg = (path[i] - a).Length();
        while (seg > 0 && walked + seg >= next && static_cast<int>(out.size()) < kResampleCount) {
            out.push_back(a + (path[i] - a) * ((next - walked) / seg));
            next += step;
        }
        walked += seg;
    }
    out.push_back(path.back());
    return out;
}

// Área com sinal (sentido do traço: positivo = anti-horário na tela com y para baixo invertido).
double SignedArea(std::span<const Vec2> pts) noexcept {
    double area = 0;
    for (size_t i = 0; i < pts.size(); ++i) {
        area += Cross(pts[i], pts[(i + 1) % pts.size()]);
    }
    return area / 2;
}

// Ângulo perto do eixo encaixa no eixo (a caixa só usa [0°, 90°)).
double SnapBoxAngle(double deg) noexcept {
    if (deg < kAxisSnapDeg || deg > kDegPerHalfTurn / 2 - kAxisSnapDeg) {
        return 0;
    }
    return deg;
}

// ---- reta ----

bool LooksLikeLine(std::span<const Vec2> pts, double length) {
    const Vec2 a = pts.front();
    const Vec2 b = pts.back();
    const double chord = (b - a).Length();
    if (chord < length * Ratio(kLineMinChordPercent)) {
        return false;
    }
    const double tolerance = std::max(kLineMinDeviationPx, chord * Ratio(kLineDeviationPercent));
    const Vec2 dir = (b - a) / chord;
    for (const Vec2& p : pts) {
        if (std::abs(Cross(dir, p - a)) > tolerance) {
            return false;
        }
    }
    return true;
}

AutoShape MakeLine(Vec2 a, Vec2 b) {
    const Vec2 d = b - a;
    const double deg = std::atan2(std::abs(d.y), std::abs(d.x)) * kDegPerHalfTurn / std::numbers::pi;
    if (deg < kAxisSnapDeg) {
        b.y = a.y;
    } else if (deg > kDegPerHalfTurn / 2 - kAxisSnapDeg) {
        b.x = a.x;
    }
    AutoShape shape;
    shape.kind = AutoShapeKind::Line;
    shape.path.push_back(a);
    AppendSegment(shape.path, a, b);
    return shape;
}

// ---- formas fechadas: caixa de menor área, e elipse inscrita ----

struct Box {
    Vec2 center;
    Vec2 e1;          // eixo "u"
    Vec2 e2;          // eixo "v"
    double a = 0;     // meia largura em u
    double b = 0;     // meia altura em v
};

Box BoxAtAngle(std::span<const Vec2> pts, double deg) {
    Box box;
    const double rad = DegToRadians(deg);
    box.e1 = Vec2(std::cos(rad), std::sin(rad));
    box.e2 = Vec2(-box.e1.y, box.e1.x);
    double u0 = HUGE_VAL;
    double u1 = -HUGE_VAL;
    double v0 = HUGE_VAL;
    double v1 = -HUGE_VAL;
    for (const Vec2& p : pts) {
        const double u = p.x * box.e1.x + p.y * box.e1.y;
        const double v = p.x * box.e2.x + p.y * box.e2.y;
        u0 = std::min(u0, u);
        u1 = std::max(u1, u);
        v0 = std::min(v0, v);
        v1 = std::max(v1, v);
    }
    box.a = (u1 - u0) / 2;
    box.b = (v1 - v0) / 2;
    const double uc = (u0 + u1) / 2;
    const double vc = (v0 + v1) / 2;
    box.center = box.e1 * uc + box.e2 * vc;
    return box;
}

Box MinAreaBox(std::span<const Vec2> pts) {
    double best_deg = 0;
    double best_area = HUGE_VAL;
    for (int step = 0; step < kBoxAngleSteps; ++step) {
        const Box box = BoxAtAngle(pts, step);
        if (box.a * box.b < best_area) {
            best_area = box.a * box.b;
            best_deg = step;
        }
    }
    return BoxAtAngle(pts, SnapBoxAngle(best_deg));
}

Vec2 Local(const Box& box, Vec2 p) noexcept {
    const Vec2 d = p - box.center;
    return Vec2(d.x * box.e1.x + d.y * box.e1.y, d.x * box.e2.x + d.y * box.e2.y);
}

Vec2 World(const Box& box, double u, double v) noexcept {
    return box.center + box.e1 * u + box.e2 * v;
}

// Erros em px (média da distância de cada ponto à borda da forma): comparáveis entre as formas.
double EllipseError(std::span<const Vec2> pts, const Box& box) {
    double sum = 0;
    for (const Vec2& p : pts) {
        const Vec2 q = Local(box, p);
        const double norm = std::hypot(q.x / box.a, q.y / box.b);
        sum += norm > 0 ? q.Length() * std::abs(1 - 1 / norm) : std::min(box.a, box.b);
    }
    return sum / static_cast<double>(pts.size());
}

double RectangleError(std::span<const Vec2> pts, const Box& box) {
    double sum = 0;
    for (const Vec2& p : pts) {
        const Vec2 q = Local(box, p);
        sum += std::min(std::abs(box.a - std::abs(q.x)), std::abs(box.b - std::abs(q.y)));
    }
    return sum / static_cast<double>(pts.size());
}

void MakeEqualSides(Box& box) noexcept {
    const double side = (box.a + box.b) / 2;
    box.a = side;
    box.b = side;
}

bool NearlyEqual(double a, double b) noexcept {
    return std::min(a, b) >= std::max(a, b) * Ratio(kRoundRatioPercent);
}

AutoShape MakeEllipse(const Box& box, Vec2 start, bool counter_clockwise) {
    AutoShape shape;
    shape.kind = NearlyEqual(box.a, box.b) ? AutoShapeKind::Circle : AutoShapeKind::Ellipse;
    Box fitted = box;
    if (shape.kind == AutoShapeKind::Circle) {
        MakeEqualSides(fitted);
    }
    const Vec2 s = Local(fitted, start);
    const double t0 = std::atan2(s.y / fitted.b, s.x / fitted.a);
    const double perimeter = std::numbers::pi * (fitted.a + fitted.b);
    const int segments = std::max(kMinEllipseSegments, static_cast<int>(std::ceil(perimeter / kAutoShapeStepPx)));
    const double dir = counter_clockwise ? 1 : -1;
    for (int i = 0; i <= segments; ++i) {
        const double t = t0 + dir * 2 * std::numbers::pi * i / segments;
        shape.path.push_back(World(fitted, fitted.a * std::cos(t), fitted.b * std::sin(t)));
    }
    return shape;
}

AutoShape MakeRectangle(const Box& box, Vec2 start, bool counter_clockwise) {
    AutoShape shape;
    shape.kind = NearlyEqual(box.a, box.b) ? AutoShapeKind::Square : AutoShapeKind::Rectangle;
    Box fitted = box;
    if (shape.kind == AutoShapeKind::Square) {
        MakeEqualSides(fitted);
    }
    // Cantos em sentido anti-horário no referencial (u, v).
    const std::array<Vec2, 4> corners = {World(fitted, fitted.a, fitted.b), World(fitted, -fitted.a, fitted.b),
                                         World(fitted, -fitted.a, -fitted.b), World(fitted, fitted.a, -fitted.b)};
    AppendPolygon(shape.path, corners, start, counter_clockwise);
    return shape;
}

bool NearlyRectangular(const std::vector<Vec2>& corners) {
    const size_t n = corners.size();
    for (size_t i = 0; i < n; ++i) {
        const Vec2 u = corners[(i + n - 1) % n] - corners[i];
        const Vec2 v = corners[(i + 1) % n] - corners[i];
        const double cosine = Dot(u, v) / (u.Length() * v.Length());
        const double deg = std::acos(std::clamp<double>(cosine, -1, 1)) * kDegPerHalfTurn / std::numbers::pi;
        if (std::abs(deg - kRightAngleDeg) > kNearRightAngleDeg) {
            return false;
        }
    }
    return true;
}

AutoShape MakePolygon(AutoShapeKind kind, const PolygonFit& fit, Vec2 start, bool counter_clockwise) {
    AutoShape shape;
    shape.kind = kind;
    AppendPolygon(shape.path, fit.corners, start, counter_clockwise);
    return shape;
}

AutoShape RecognizeClosed(std::span<const Vec2> pts) {
    const Box box = MinAreaBox(pts);
    if (box.a < kMinShapeRadiusPx || box.b < kMinShapeRadiusPx) {
        return {};
    }
    const double scale = std::sqrt(box.a * box.b);
    const double ellipse_error = EllipseError(pts, box) / scale;
    const double rectangle_error = RectangleError(pts, box) / scale;
    const PolygonFit triangle = FitPolygon(pts, 3);
    const PolygonFit quad = FitPolygon(pts, 4);
    const double triangle_error = triangle.ok ? triangle.error_px / scale : HUGE_VAL;
    const double quad_error = quad.ok ? quad.error_px / scale : HUGE_VAL;
    const double simple_best = std::min({ellipse_error, rectangle_error, triangle_error});
    const bool use_quad = quad_error + Ratio(kSimplerShapeMarginPercent) < simple_best &&
                          !NearlyRectangular(quad.corners);
    if (std::min(simple_best, quad_error) > Ratio(kShapeMaxErrorPercent)) {
        return {};
    }
    // Sentido do traço no referencial da caixa (e1, e2 formam base positiva).
    const bool counter_clockwise = SignedArea(pts) >= 0;
    if (use_quad) {
        return MakePolygon(AutoShapeKind::Quadrilateral, quad, pts.front(), counter_clockwise);
    }
    if (simple_best > Ratio(kShapeMaxErrorPercent)) {
        return {};
    }
    if (simple_best == ellipse_error) {
        return MakeEllipse(box, pts.front(), counter_clockwise);
    }
    if (simple_best == triangle_error) {
        return MakePolygon(AutoShapeKind::Triangle, triangle, pts.front(), counter_clockwise);
    }
    return MakeRectangle(box, pts.front(), counter_clockwise);
}

} // namespace

HeldTail FindHeldTail(std::span<const StrokePoint> points, double release_ms, double radius_px) {
    HeldTail tail;
    if (points.empty()) {
        return tail;
    }
    const Vec2 last = points.back().pos;
    const double radius2 = radius_px * radius_px;
    size_t begin = points.size() - 1;
    while (begin > 0 && (points[begin - 1].pos - last).LengthSquared() <= radius2) {
        --begin;
    }
    tail.begin = begin;
    const double arrived = points[begin].timestamp;
    if (release_ms > 0 && arrived > 0 && release_ms > arrived) {
        tail.held_ms = release_ms - arrived;
    }
    return tail;
}

AutoShape RecognizeAutoShape(std::span<const Vec2> path) {
    if (path.size() < 2) {
        return {};
    }
    const double length = PathLength(path);
    if (length < kMinShapeLengthPx) {
        return {};
    }
    const std::vector<Vec2> pts = Resample(path, length);
    if (LooksLikeLine(pts, length)) {
        return MakeLine(path.front(), path.back());
    }
    if ((path.back() - path.front()).Length() <= length * Ratio(kClosedGapPercent)) {
        return RecognizeClosed(pts);
    }
    return {};
}

} // namespace Draw
