#include "stroke_guide.hpp"
#include <cmath>

namespace Draw {

namespace {

// Abaixo disto (px de canvas) dois pontos contam como o mesmo: não há direção entre eles.
constexpr double kGuideEpsilonPx = 1e-6;
// Posição de fábrica dos pontos de fuga, em fração da folha.
constexpr double kHorizonOutsideFraction = 0.25;   // dois pontos: quanto ficam fora, de cada lado
constexpr double kThirdPointAboveFraction = 1.0;   // três pontos: quanto o terceiro fica acima

[[nodiscard]] double Dot(Vec2 a, Vec2 b) noexcept {
    return a.x * b.x + a.y * b.y;
}

void PushDirection(GuideDirections& out, Vec2 delta) noexcept {
    const double length = delta.Length();
    if (length < kGuideEpsilonPx || out.count >= kMaxGuideDirections) {
        return;
    }
    out.dirs[out.count] = delta / length;
    ++out.count;
}

} // namespace

size_t VanishingCountOf(GuideKind kind) noexcept {
    switch (kind) {
        case GuideKind::Perspective1: return 1;
        case GuideKind::Perspective2: return 2;
        case GuideKind::Perspective3: return 3;
        case GuideKind::Off:
        case GuideKind::Ruler:
        case GuideKind::RulerOnLine:
        case GuideKind::Ellipse:
        case GuideKind::Curve:
            return 0;
    }
    return 0;
}

size_t StrokeGuide::VanishingCount() const noexcept {
    return VanishingCountOf(kind);
}

bool StrokeGuide::Snaps() const noexcept {
    if (UsesRuler()) {
        return has_ruler;
    }
    if (kind == GuideKind::Ellipse) {
        return has_ellipse;
    }
    if (kind == GuideKind::Curve) {
        return curve_nodes.size() >= 2;
    }
    return VanishingCount() > 0 && vanishing_kind == kind;
}

GuidePath StrokeGuide::Path() const {
    if (!UsesPath() || !Snaps()) {
        return {};
    }
    return kind == GuideKind::Ellipse ? GuidePath::OfEllipse(ellipse) : GuidePath::OfCurve(curve_nodes);
}

void PlaceDefaultVanishingPoints(StrokeGuide& guide, GuideKind kind, int32_t width, int32_t height) noexcept {
    const double w = static_cast<double>(width);
    const double h = static_cast<double>(height);
    const double horizon_y = h * 0.5;
    if (VanishingCountOf(kind) == 1) {
        guide.vanishing[0] = Vec2(w * 0.5, horizon_y);
    } else {
        guide.vanishing[0] = Vec2(-w * kHorizonOutsideFraction, horizon_y);
        guide.vanishing[1] = Vec2(w + w * kHorizonOutsideFraction, horizon_y);
        guide.vanishing[2] = Vec2(w * 0.5, -h * kThirdPointAboveFraction);
    }
    guide.vanishing_kind = kind;
}

GuideDirections DirectionsFrom(const StrokeGuide& guide, Vec2 origin) noexcept {
    GuideDirections out;
    if (!guide.Snaps()) {
        return out;
    }
    if (guide.UsesRuler()) {
        PushDirection(out, guide.ruler_b - guide.ruler_a);
        return out;
    }
    const size_t points = guide.VanishingCount();
    for (size_t i = 0; i < points; ++i) {
        PushDirection(out, guide.vanishing[i] - origin);
    }
    if (guide.kind == GuideKind::Perspective1) {
        // Com um ponto de fuga, as faces de frente ficam paralelas à folha.
        PushDirection(out, Vec2(1, 0));
        PushDirection(out, Vec2(0, 1));
    } else if (guide.kind == GuideKind::Perspective2) {
        // Com dois, as verticais são perpendiculares ao horizonte.
        const Vec2 horizon = guide.vanishing[1] - guide.vanishing[0];
        PushDirection(out, horizon.Length() < kGuideEpsilonPx ? Vec2(0, 1) : Vec2(-horizon.y, horizon.x));
    }
    return out;
}

Vec2 SnapRulerAngle(Vec2 a, Vec2 b, double step_deg) noexcept {
    const Vec2 delta = b - a;
    const double length = delta.Length();
    if (length < kGuideEpsilonPx || step_deg <= 0) {
        return b;
    }
    const double step = DegToRad(step_deg);
    const double angle = std::round(std::atan2(delta.y, delta.x) / step) * step;
    return a + Vec2(std::cos(angle), std::sin(angle)) * length;
}

void GuideSnap::Begin(const StrokeGuide& guide, Vec2 start, double decide_distance) {
    passed_.clear();
    path_ = guide.Path();
    if (!path_.Empty()) {
        along_ = path_.Nearest(start);
        origin_ = path_.At(along_);
        active_ = true;
        return;
    }
    directions_ = DirectionsFrom(guide, start);
    origin_ = start;
    decide_distance_ = decide_distance;
    active_ = directions_.count > 0;
    decided_ = directions_.count == 1;
    if (decided_) {
        direction_ = directions_.dirs[0];
    }
    if (active_ && guide.kind == GuideKind::RulerOnLine) {
        // Régua livre: a reta do traço é a própria régua, não a paralela que passa pelo começo.
        origin_ = guide.ruler_a + direction_ * Dot(start - guide.ruler_a, direction_);
    }
}

Vec2 GuideSnap::WalkPath(Vec2 raw) {
    const double from = along_;
    along_ = path_.Follow(from, raw);
    const double walked = along_ - from;
    const int steps = static_cast<int>(std::ceil(std::abs(walked) / kGuidePathStepPx));
    passed_.clear();
    for (int i = 1; i < steps; ++i) {
        passed_.push_back(path_.At(from + walked * i / steps));
    }
    return path_.At(along_);
}

Vec2 GuideSnap::Apply(Vec2 raw) {
    if (!active_) {
        return raw;
    }
    if (!path_.Empty()) {
        return WalkPath(raw);
    }
    const Vec2 delta = raw - origin_;
    if (!decided_) {
        if (delta.Length() < decide_distance_) {
            return origin_;
        }
        // A direção mais alinhada com o movimento (nos dois sentidos da reta).
        double best = -1;
        for (size_t i = 0; i < directions_.count; ++i) {
            const double alignment = std::abs(Dot(delta, directions_.dirs[i]));
            if (alignment > best) {
                best = alignment;
                direction_ = directions_.dirs[i];
            }
        }
        decided_ = true;
    }
    return origin_ + direction_ * Dot(delta, direction_);
}

} // namespace Draw
