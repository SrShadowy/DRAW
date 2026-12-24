#include "shape_tool.hpp"
#include "stroke_guide.hpp"
#include "../brush/stroke_auto_shape_detail.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace Draw {

namespace {

// A curva do motor sai de cada ponto com o embalo dos dois anteriores: chegando ao canto em passos de
// 2 px, passava ~0,3 px dele antes de virar. Os passos finais de cada lado caem pela metade, um a um,
// até este tamanho (px).
constexpr double kCornerApproachPx = 0.02;

// O lado `from` → `corner`, sem o primeiro ponto (já está no caminho).
void AppendSideIntoCorner(std::vector<Vec2>& path, Vec2 from, Vec2 corner) {
    const Vec2 side = corner - from;
    const double length = side.Length();
    if (length > 0) {
        const Vec2 direction = side * (1.0 / length);
        double left = std::min(AutoShapeDetail::kAutoShapeStepPx, length / 2);
        AutoShapeDetail::AppendSegment(path, from, corner - direction * left);
        while (left > kCornerApproachPx) {
            left /= 2;
            path.push_back(corner - direction * left);
        }
    }
    path.push_back(corner);
}

// Contorno fechado de lados retos, começando em corners[0].
std::vector<Vec2> ClosedPolygon(const std::vector<Vec2>& corners) {
    std::vector<Vec2> path = {corners.front()};
    for (size_t side = 0; side < corners.size(); ++side) {
        AppendSideIntoCorner(path, corners[side], corners[(side + 1) % corners.size()]);
    }
    return path;
}

// Vértices na elipse inscrita na caixa, o primeiro no meio do lado onde o arraste começou. `inner` < 1
// põe os ímpares para dentro (estrela). Com a caixa quadrada, a forma é regular.
std::vector<Vec2> RadialCorners(Vec2 a, Vec2 b, int count, double inner) {
    const Vec2 center = (a + b) * 0.5;
    const Vec2 radius = (b - a) * 0.5;
    std::vector<Vec2> corners;
    for (int i = 0; i < count; ++i) {
        const double t = 2 * std::numbers::pi * i / count;
        const double reach = (i % 2 == 1) ? inner : 1.0;
        corners.push_back(Vec2(center.x + radius.x * reach * std::sin(t), center.y - radius.y * reach * std::cos(t)));
    }
    return corners;
}

std::vector<Vec2> ArrowCorners(Vec2 tail, Vec2 tip) {
    // Frações do comprimento da seta.
    constexpr double kHeadLength = 0.35;
    constexpr double kHeadHalfWidth = 0.2;
    constexpr double kShaftHalfWidth = 0.075;
    const Vec2 along = tip - tail;
    const Vec2 across(-along.y, along.x);
    const Vec2 neck = tip - along * kHeadLength;
    return {tail + across * kShaftHalfWidth, neck + across * kShaftHalfWidth, neck + across * kHeadHalfWidth, tip,
            neck - across * kHeadHalfWidth,  neck - across * kShaftHalfWidth, tail - across * kShaftHalfWidth};
}

std::vector<Vec2> RoundedRectanglePath(Vec2 a, Vec2 b) {
    constexpr double kCornerRadiusOfShortSide = 0.25;
    const Vec2 lo(std::min(a.x, b.x), std::min(a.y, b.y));
    const Vec2 hi(std::max(a.x, b.x), std::max(a.y, b.y));
    const double r = std::min(hi.x - lo.x, hi.y - lo.y) * kCornerRadiusOfShortSide;
    const std::array<Vec2, 4> centers = {Vec2(hi.x - r, lo.y + r), Vec2(hi.x - r, hi.y - r),
                                         Vec2(lo.x + r, hi.y - r), Vec2(lo.x + r, lo.y + r)};
    const int steps = std::max(1, static_cast<int>(std::ceil(r * std::numbers::pi / 2 /
                                                             AutoShapeDetail::kAutoShapeStepPx)));
    std::vector<Vec2> path = {Vec2(lo.x + r, lo.y)};
    for (size_t corner = 0; corner < centers.size(); ++corner) {
        for (int i = 0; i <= steps; ++i) {
            const double t = std::numbers::pi / 2 * (static_cast<double>(corner) - 1 + static_cast<double>(i) / steps);
            const Vec2 p = centers[corner] + Vec2(std::cos(t), std::sin(t)) * r;
            if (i == 0) {
                AutoShapeDetail::AppendSegment(path, path.back(), p);   // o lado reto até a curva
            } else {
                path.push_back(p);
            }
        }
    }
    AutoShapeDetail::AppendSegment(path, path.back(), path.front());
    path.back() = path.front();
    return path;
}

// Curva do coração (x = 16 sen³t, y = 13 cos t − 5 cos 2t − 2 cos 3t − cos 4t), esticada para a caixa. Vai
// de um bico ao outro e volta; perto deles os pontos ficam juntos sozinhos, e o bico sai vivo.
std::vector<Vec2> HeartPath(Vec2 a, Vec2 b) {
    constexpr double kMaxSpeed = 33;    // unidades da curva por radiano, no trecho mais rápido
    constexpr double kUnitsAcross = 28; // menor lado da curva, nas mesmas unidades
    constexpr int kMinSteps = 64;
    const double span = std::max(std::abs(b.x - a.x), std::abs(b.y - a.y));
    const double length = 2 * std::numbers::pi * kMaxSpeed * span / kUnitsAcross;
    const int steps = std::max(kMinSteps, static_cast<int>(std::ceil(length / AutoShapeDetail::kAutoShapeStepPx)));
    std::vector<Vec2> path;
    path.reserve(static_cast<size_t>(steps) + 1);
    Vec2 lo(0, 0);
    Vec2 hi(0, 0);
    for (int i = 0; i < steps; ++i) {
        const double t = 2 * std::numbers::pi * i / steps;
        const double s = std::sin(t);
        const Vec2 p(16 * s * s * s, -(13 * std::cos(t) - 5 * std::cos(2 * t) - 2 * std::cos(3 * t) - std::cos(4 * t)));
        lo = Vec2(std::min(lo.x, p.x), std::min(lo.y, p.y));
        hi = Vec2(std::max(hi.x, p.x), std::max(hi.y, p.y));
        path.push_back(p);
    }
    for (Vec2& p : path) {
        p = Vec2(a.x + (b.x - a.x) * (p.x - lo.x) / (hi.x - lo.x), a.y + (b.y - a.y) * (p.y - lo.y) / (hi.y - lo.y));
    }
    path.push_back(path.front());
    return path;
}

std::vector<Vec2> EllipsePath(Vec2 a, Vec2 b) {
    std::vector<Vec2> path;
    const Vec2 center = (a + b) * 0.5;
    const Vec2 radius = (a - b) * 0.5;   // com sinal: o ângulo inicial cai do lado de `a`
    const int segments = AutoShapeDetail::EllipseSegments(std::abs(radius.x), std::abs(radius.y));
    path.reserve(static_cast<size_t>(segments) + 1);
    for (int i = 0; i < segments; ++i) {
        const double t = std::numbers::pi / 4 + 2 * std::numbers::pi * i / segments;
        path.push_back(Vec2(center.x + radius.x * std::cos(t), center.y + radius.y * std::sin(t)));
    }
    path.push_back(path.front());
    return path;
}

} // namespace

ShapeEnds ShapeEndsFromDrag(const ShapeSettings& settings, Vec2 start, Vec2 cursor, bool keep_proportion) noexcept {
    Vec2 end = cursor;
    if (keep_proportion && ShapeHasDirection(settings.kind)) {
        end = SnapRulerAngle(start, cursor, kShapeLineAngleStepDeg);
    } else if (keep_proportion) {
        const Vec2 d = cursor - start;
        const double side = std::max(std::abs(d.x), std::abs(d.y));
        end = Vec2(start.x + std::copysign(side, d.x), start.y + std::copysign(side, d.y));
    }
    return {settings.from_center ? start - (end - start) : start, end};
}

std::vector<Vec2> ShapePath(ShapeKind kind, const ShapeEnds& ends, int points) {
    constexpr double kStarInnerRadius = 0.45;
    const auto [a, b] = ends;
    const int count = std::clamp(points, kMinShapePoints, kMaxShapePoints);
    switch (kind) {
        case ShapeKind::Line: {
            std::vector<Vec2> path = {a};
            AutoShapeDetail::AppendSegment(path, a, b);
            return path;
        }
        case ShapeKind::Rectangle: return ClosedPolygon({a, Vec2(b.x, a.y), b, Vec2(a.x, b.y)});
        case ShapeKind::Ellipse: return EllipsePath(a, b);
        case ShapeKind::RoundedRectangle: return RoundedRectanglePath(a, b);
        case ShapeKind::Triangle: return ClosedPolygon({Vec2((a.x + b.x) / 2, a.y), b, Vec2(a.x, b.y)});
        case ShapeKind::Diamond: return ClosedPolygon(RadialCorners(a, b, 4, 1.0));
        case ShapeKind::Polygon: return ClosedPolygon(RadialCorners(a, b, count, 1.0));
        case ShapeKind::Star: return ClosedPolygon(RadialCorners(a, b, 2 * count, kStarInnerRadius));
        case ShapeKind::Arrow: return ClosedPolygon(ArrowCorners(a, b));
        case ShapeKind::Heart: return HeartPath(a, b);
    }
    return {a};
}

} // namespace Draw
