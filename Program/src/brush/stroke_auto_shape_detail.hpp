#pragma once

// Interno da forma automática (F26): auxiliares e tolerâncias compartilhados entre
// stroke_auto_shape.cpp, stroke_auto_shape_polygon.cpp e a ferramenta Formas (tools/shape_tool.cpp, F54).
#include "stroke_auto_shape.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>

namespace Draw::AutoShapeDetail {

inline constexpr double kPercent = 100;
inline constexpr double kAxisSnapDeg = 4;          // inclinação até isto do eixo encaixa no eixo
inline constexpr double kAutoShapeStepPx = 2;      // passo dos pontos do caminho desenhado
inline constexpr double kDegPerHalfTurn = 180;
inline constexpr int kMinEllipseSegments = 24;

[[nodiscard]] inline double Ratio(double percent) noexcept {
    return percent / kPercent;
}

[[nodiscard]] inline double DegToRadians(double deg) noexcept {
    return deg * std::numbers::pi / kDegPerHalfTurn;
}

[[nodiscard]] inline double Cross(Vec2 a, Vec2 b) noexcept {
    return a.x * b.y - a.y * b.x;
}

[[nodiscard]] inline double Dot(Vec2 a, Vec2 b) noexcept {
    return a.x * b.x + a.y * b.y;
}

// Distância de `p` ao segmento [a, b].
[[nodiscard]] inline double SegmentDistance(Vec2 p, Vec2 a, Vec2 b) noexcept {
    const Vec2 ab = b - a;
    const double len2 = ab.LengthSquared();
    const double t = len2 > 0 ? std::clamp<double>(Dot(p - a, ab) / len2, 0, 1) : 0;
    return (p - (a + ab * t)).Length();
}

inline void AppendSegment(std::vector<Vec2>& out, Vec2 a, Vec2 b) {
    const int steps = std::max(1, static_cast<int>(std::ceil((b - a).Length() / kAutoShapeStepPx)));
    for (int i = 1; i <= steps; ++i) {
        out.push_back(a + (b - a) * (static_cast<double>(i) / steps));
    }
}

// A curva do motor sai de cada ponto com o embalo dos dois anteriores: chegando ao canto em passos de
// 2 px, passava ~0,3 px dele antes de virar. Os passos finais de cada lado caem pela metade, um a um,
// até este tamanho (px).
inline constexpr double kCornerApproachPx = 1 / double{50};

// O lado `from` → `corner`, sem o primeiro ponto (já está no caminho).
inline void AppendSideIntoCorner(std::vector<Vec2>& path, Vec2 from, Vec2 corner) {
    const Vec2 side = corner - from;
    const double length = side.Length();
    if (length > 0) {
        const Vec2 direction = side * (1 / length);
        double left = std::min(kAutoShapeStepPx, length / 2);
        AppendSegment(path, from, corner - direction * left);
        while (left > kCornerApproachPx) {
            left /= 2;
            path.push_back(corner - direction * left);
        }
    }
    path.push_back(corner);
}

// Em quantos trechos dividir a elipse de raios `a` e `b` para o passo ficar em ~kAutoShapeStepPx.
[[nodiscard]] inline int EllipseSegments(double a, double b) noexcept {
    const double perimeter = std::numbers::pi * (a + b);
    return std::max(kMinEllipseSegments, static_cast<int>(std::ceil(perimeter / kAutoShapeStepPx)));
}

// Polígono fechado como caminho: começa no canto mais perto de `start`, no sentido do traço.
inline void AppendPolygon(std::vector<Vec2>& out, std::span<const Vec2> ccw_corners, Vec2 start,
                          bool counter_clockwise) {
    const size_t n = ccw_corners.size();
    size_t first = 0;
    for (size_t i = 1; i < n; ++i) {
        if ((ccw_corners[i] - start).LengthSquared() < (ccw_corners[first] - start).LengthSquared()) {
            first = i;
        }
    }
    const size_t dir = counter_clockwise ? 1 : n - 1;   // n - 1 = um passo para trás (mod n)
    out.push_back(ccw_corners[first]);
    size_t at = first;
    for (size_t side = 0; side < n; ++side) {
        const size_t next = (at + dir) % n;
        AppendSideIntoCorner(out, ccw_corners[at], ccw_corners[next]);
        at = next;
    }
}

// Triângulo ou quadrilátero (stroke_auto_shape_polygon.cpp): cantos em sentido anti-horário e erro
// médio em px (distância de cada ponto à borda). `ok` falso = degenerado (canto achatado ou fino).
struct PolygonFit {
    bool ok = false;
    std::vector<Vec2> corners;
    double error_px = 0;
};
[[nodiscard]] PolygonFit FitPolygon(std::span<const Vec2> pts, size_t sides);

} // namespace Draw::AutoShapeDetail
