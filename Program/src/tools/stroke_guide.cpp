#include "stroke_guide.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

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

GuidePath GuideRuler::Path() const {
    if (IsStraightRuler(kind)) {
        return {};
    }
    return kind == GuideKind::Ellipse ? GuidePath::OfEllipse(ellipse) : GuidePath::OfCurve(curve_nodes);
}

double GuideRuler::DistanceTo(Vec2 p) const {
    if (!IsStraightRuler(kind)) {
        const GuidePath path = Path();
        return (p - path.At(path.Nearest(p))).Length();
    }
    const Vec2 run = b - a;
    const Vec2 delta = p - a;
    const double length = run.Length();
    if (length < kGuideEpsilonPx) {
        return delta.Length();
    }
    return std::abs(run.x * delta.y - run.y * delta.x) / length;
}

bool StrokeGuide::Snaps() const noexcept {
    return IsRuler(kind) ? !rulers.empty() : VanishingCount() > 0 && vanishing_kind == kind;
}

bool StrokeGuide::AwaitsRuler() const noexcept {
    return IsRuler(kind) && std::ranges::none_of(rulers, [this](const GuideRuler& r) { return r.kind == kind; });
}

const GuideRuler* StrokeGuide::Selected() const noexcept {
    return selected && *selected < rulers.size() ? &rulers[*selected] : nullptr;
}

const GuideRuler* StrokeGuide::RulerFor(Vec2 start) const {
    if (!IsRuler(kind)) {
        return nullptr;
    }
    const GuideRuler* nearest = nullptr;
    double best = 0;
    for (const GuideRuler& ruler : rulers) {
        const double distance = ruler.DistanceTo(start);
        if (!nearest || distance < best) {
            nearest = &ruler;
            best = distance;
        }
    }
    return nearest;
}

void StrokeGuide::ChooseKind(GuideKind next) {
    kind = next;
    if (!IsRuler(next)) {
        return;   // desligada ou em perspectiva, as réguas esperam como estão
    }
    if (Selected() && rulers[*selected].kind == next) {
        return;   // religar a guia mantém a escolha
    }
    if (Selected() && IsStraightRuler(next) && IsStraightRuler(rulers[*selected].kind)) {
        rulers[*selected].kind = next;
        return;
    }
    selected.reset();
    for (size_t i = 0; i < rulers.size(); ++i) {
        if (rulers[i].kind == next) {
            selected = i;
        }
    }
}

void StrokeGuide::Add(GuideRuler ruler) {
    rulers.push_back(std::move(ruler));
    Select(rulers.size() - 1);
}

void StrokeGuide::Select(size_t index) {
    selected = index;
    kind = rulers[index].kind;
}

void StrokeGuide::Remove(size_t index) {
    if (index >= rulers.size()) {
        return;
    }
    rulers.erase(rulers.begin() + static_cast<std::ptrdiff_t>(index));
    selected.reset();
    if (!rulers.empty()) {
        Select(rulers.size() - 1);
    }
}

void StrokeGuide::RemoveAll() noexcept {
    rulers.clear();
    selected.reset();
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

GuideDirections DirectionsFrom(const StrokeGuide& guide, Vec2 origin) {
    GuideDirections out;
    if (!guide.Snaps()) {
        return out;
    }
    if (const GuideRuler* ruler = guide.RulerFor(origin)) {
        PushDirection(out, ruler->b - ruler->a);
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
    const GuideRuler* ruler = guide.RulerFor(start);
    path_ = ruler ? ruler->Path() : GuidePath();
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
    if (active_ && ruler && ruler->kind == GuideKind::RulerOnLine) {
        // Régua livre: a reta do traço é a própria régua, não a paralela que passa pelo começo.
        origin_ = ruler->a + direction_ * Dot(start - ruler->a, direction_);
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
