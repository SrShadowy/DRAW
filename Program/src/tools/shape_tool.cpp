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

} // namespace

ShapeEnds ShapeEndsFromDrag(const ShapeSettings& settings, Vec2 start, Vec2 cursor, bool keep_proportion) noexcept {
    Vec2 end = cursor;
    if (keep_proportion && settings.kind == ShapeKind::Line) {
        end = SnapRulerAngle(start, cursor, kShapeLineAngleStepDeg);
    } else if (keep_proportion) {
        const Vec2 d = cursor - start;
        const double side = std::max(std::abs(d.x), std::abs(d.y));
        end = Vec2(start.x + std::copysign(side, d.x), start.y + std::copysign(side, d.y));
    }
    return {settings.from_center ? start - (end - start) : start, end};
}

std::vector<Vec2> ShapePath(ShapeKind kind, const ShapeEnds& ends) {
    const auto [a, b] = ends;
    std::vector<Vec2> path;
    if (kind == ShapeKind::Line) {
        path.push_back(a);
        AutoShapeDetail::AppendSegment(path, a, b);
        return path;
    }
    if (kind == ShapeKind::Rectangle) {
        const std::array<Vec2, 4> corners = {a, Vec2(b.x, a.y), b, Vec2(a.x, b.y)};
        path.push_back(a);
        for (size_t side = 0; side < corners.size(); ++side) {
            const Vec2 corner = corners[(side + 1) % corners.size()];
            AppendSideIntoCorner(path, corners[side], corner);
        }
        return path;
    }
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

} // namespace Draw
