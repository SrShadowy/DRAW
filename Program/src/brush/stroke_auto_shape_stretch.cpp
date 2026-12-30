#include "stroke_auto_shape_stretch.hpp"
#include "stroke_auto_shape_detail.hpp"

#include <utility>

namespace Draw {

using namespace AutoShapeDetail;

namespace {

constexpr double kMinHalfSidePx = 1;
// Caneta parada quase no meio do eixo: não há lado para seguir, e a direita ou o alto da tela aumentam.
constexpr double kNoSidePercent = 10;
constexpr double kLineSnapDeg = 15;

struct Axes {
    Vec2 across;   // o eixo mais perto da largura da tela
    Vec2 along;    // o perpendicular, para o alto da tela
};

struct Span {
    double middle = 0;
    double half = 0;
};

// Ângulo dos lados do retângulo: em múltiplos de 90° todos apontam para o mesmo lugar.
double SideAngle(const std::vector<Vec2>& path) {
    constexpr int kQuarterTurns = 4;
    Vec2 sum;
    for (size_t i = 1; i < path.size(); ++i) {
        const Vec2 step = path[i] - path[i - 1];
        const double angle = kQuarterTurns * std::atan2(step.y, step.x);
        sum = sum + Vec2(std::cos(angle), std::sin(angle)) * step.Length();
    }
    return std::atan2(sum.y, sum.x) / kQuarterTurns;
}

// Ângulo do eixo maior da elipse (momentos de segunda ordem dos pontos). O último ponto repete o primeiro.
double LongAxisAngle(const std::vector<Vec2>& closed_path) {
    const std::span<const Vec2> path(closed_path.data(), closed_path.size() - 1);
    Vec2 mean;
    for (const Vec2 p : path) {
        mean = mean + p;
    }
    mean = mean / static_cast<double>(path.size());
    double xx = 0;
    double yy = 0;
    double xy = 0;
    for (const Vec2 p : path) {
        const Vec2 d = p - mean;
        xx += d.x * d.x;
        yy += d.y * d.y;
        xy += d.x * d.y;
    }
    return std::atan2(2 * xy, xx - yy) / 2;
}

Axes AxesOf(const AutoShape& shape, const AutoShapeStretch& stretch) {
    Vec2 across = stretch.screen_right;
    const bool has_sides = shape.kind == AutoShapeKind::Rectangle || shape.kind == AutoShapeKind::Square;
    if (has_sides || shape.kind == AutoShapeKind::Ellipse) {
        const double angle = has_sides ? SideAngle(shape.path) : LongAxisAngle(shape.path);
        across = Vec2(std::cos(angle), std::sin(angle));
    }
    Vec2 along(-across.y, across.x);
    if (std::abs(Dot(along, stretch.screen_right)) > std::abs(Dot(across, stretch.screen_right))) {
        std::swap(across, along);
    }
    const auto towards = [](Vec2 axis, Vec2 direction) { return Dot(axis, direction) < 0 ? axis * -1 : axis; };
    return {towards(across, stretch.screen_right), towards(along, stretch.screen_up)};
}

Span SpanAlong(const std::vector<Vec2>& path, Vec2 axis) {
    double low = Dot(path.front(), axis);
    double high = low;
    for (const Vec2 p : path) {
        low = std::min(low, Dot(p, axis));
        high = std::max(high, Dot(p, axis));
    }
    return {(low + high) / 2, (high - low) / 2};
}

// Quanto a forma cresce num eixo (1 = nada).
double Growth(const Span& span, Vec2 axis, const AutoShapeStretch& stretch) {
    const double half = std::max(span.half, kMinHalfSidePx);
    const double offset = Dot(stretch.grab, axis) - span.middle;
    const double side = offset < -half * Ratio(kNoSidePercent) ? -1 : 1;
    const double wanted = half + side * Dot(stretch.to - stretch.grab, axis);
    return std::max(wanted, kMinHalfSidePx) / half;
}

AutoShape StretchLine(const AutoShape& line, const AutoShapeStretch& stretch) {
    const Vec2 start = line.path.front();
    Vec2 reach = line.path.back() + (stretch.to - stretch.grab) - start;
    if (stretch.keep_proportion) {
        const double step = DegToRadians(kLineSnapDeg);
        const double angle = std::round(std::atan2(reach.y, reach.x) / step) * step;
        const Vec2 direction(std::cos(angle), std::sin(angle));
        reach = direction * std::max(Dot(reach, direction), kMinHalfSidePx);
    }
    AutoShape out;
    out.kind = AutoShapeKind::Line;
    out.path.push_back(start);
    AppendSegment(out.path, start, start + reach);
    return out;
}

AutoShapeKind KindAfter(AutoShapeKind kind, bool same_growth) {
    if (!same_growth && kind == AutoShapeKind::Circle) {
        return AutoShapeKind::Ellipse;
    }
    if (!same_growth && kind == AutoShapeKind::Square) {
        return AutoShapeKind::Rectangle;
    }
    return kind;
}

} // namespace

AutoShape StretchAutoShape(const AutoShape& shape, const AutoShapeStretch& stretch) {
    if (shape.kind == AutoShapeKind::None || shape.path.size() < 2) {
        return shape;
    }
    if (shape.kind == AutoShapeKind::Line) {
        return StretchLine(shape, stretch);
    }
    const Axes axes = AxesOf(shape, stretch);
    const Span width = SpanAlong(shape.path, axes.across);
    const Span height = SpanAlong(shape.path, axes.along);
    double wider = Growth(width, axes.across, stretch);
    double taller = Growth(height, axes.along, stretch);
    if (stretch.keep_proportion) {   // vale o eixo que mais mudou
        wider = std::abs(wider - 1) >= std::abs(taller - 1) ? wider : taller;
        taller = wider;
    }
    const auto place = [&](Vec2 p) {
        return axes.across * (width.middle + (Dot(p, axes.across) - width.middle) * wider) +
               axes.along * (height.middle + (Dot(p, axes.along) - height.middle) * taller);
    };
    AutoShape out;
    out.kind = KindAfter(shape.kind, wider == taller);
    out.path.push_back(place(shape.path.front()));
    for (size_t i = 1; i < shape.path.size(); ++i) {
        AppendSegment(out.path, out.path.back(), place(shape.path[i]));   // o passo entre pontos não estica junto
    }
    return out;
}

} // namespace Draw
