#include "ruler_edit.hpp"
#include "../core/linework/linework_editing.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>
#include <vector>

namespace Draw {

namespace {

constexpr double kQuarterTurn = kPi / 2;

[[nodiscard]] double Distance(Vec2 a, Vec2 b) noexcept {
    return (a - b).Length();
}

[[nodiscard]] Vec2 Middle(Vec2 a, Vec2 b) noexcept {
    return Vec2(std::midpoint(a.x, b.x), std::midpoint(a.y, b.y));
}

} // namespace

std::array<Vec2, kEllipseRimHandles> EllipseRimHandles(const GuideEllipse& ellipse) noexcept {
    std::array<Vec2, kEllipseRimHandles> handles;
    for (size_t i = 0; i < handles.size(); ++i) {
        handles[i] = ellipse.At(kQuarterTurn * static_cast<double>(i));
    }
    return handles;
}

std::optional<size_t> RulerEdit::RulerAt(const StrokeGuide& guide, Vec2 at, double hit) {
    const std::optional<Hit> found = HitTest(guide, at, hit);
    return found ? std::optional<size_t>(found->ruler) : std::nullopt;
}

// As alças de todas valem antes do corpo de qualquer uma; em cada passada, a escolhida primeiro e
// depois da mais nova para a mais antiga.
std::optional<RulerEdit::Hit> RulerEdit::HitTest(const StrokeGuide& guide, Vec2 at, double hit) {
    if (!IsRuler(guide.kind) || guide.rulers.empty()) {
        return std::nullopt;
    }
    std::vector<size_t> order;
    if (guide.Selected()) {
        order.push_back(*guide.selected);
    }
    for (size_t i = guide.rulers.size(); i-- > 0;) {
        if (guide.selected != i) {
            order.push_back(i);
        }
    }
    for (const size_t i : order) {
        if (std::optional<Hit> handle = HitHandle(guide.rulers[i], at, hit)) {
            handle->ruler = i;
            return handle;
        }
    }
    for (const size_t i : order) {
        const GuideRuler& ruler = guide.rulers[i];
        // Na reta, o corpo é o trecho entre as alças, não a linha que atravessa a folha.
        const double distance =
            IsStraightRuler(ruler.kind) ? DistanceToSegment(at, ruler.a, ruler.b) : ruler.DistanceTo(at);
        if (distance <= hit) {
            return Hit{i, Part::Body, 0};
        }
    }
    return std::nullopt;
}

std::optional<RulerEdit::Hit> RulerEdit::HitHandle(const GuideRuler& ruler, Vec2 at, double hit) {
    std::optional<Hit> found;
    const auto nearest_of = [&](const auto& handles, Part part) {
        double best = hit;
        for (size_t i = 0; i < handles.size(); ++i) {
            const double distance = Distance(handles[i], at);
            if (distance <= best) {
                best = distance;
                found = Hit{0, part, i};
            }
        }
    };
    if (IsStraightRuler(ruler.kind)) {
        nearest_of(std::array{ruler.a, ruler.b}, Part::StraightEnd);
    } else if (ruler.kind == GuideKind::Curve) {
        nearest_of(ruler.curve_nodes, Part::CurveNode);
    } else {
        nearest_of(EllipseRimHandles(ruler.ellipse), Part::EllipseRim);
        if (!found) {
            nearest_of(std::array{ruler.ellipse.center}, Part::EllipseCenter);
        }
    }
    return found;
}

void RulerEdit::Press(StrokeGuide& guide, Vec2 at, double hit) {
    start_ = at;
    last_ = at;
    dragging_ = false;
    grab_ = Hit{0, Part::New, 0};
    if (const std::optional<Hit> found = HitTest(guide, at, hit)) {
        grab_ = *found;
        was_selected_ = guide.selected == found->ruler;
        guide.Select(found->ruler);
    }
    kind_ = guide.kind;
}

bool RulerEdit::Move(StrokeGuide& guide, Vec2 at, double slack, bool constrain) {
    if (grab_.part == Part::None || guide.kind != kind_) {
        return false;   // o tipo da guia mudou no meio do arraste
    }
    const bool drawing = grab_.part == Part::New;
    if (!dragging_ && Distance(start_, at) < (drawing ? std::max(slack, kMinRulerLengthPx) : slack)) {
        return false;
    }
    if (drawing && !dragging_) {
        GuideRuler ruler;
        ruler.kind = IsRuler(kind_) ? kind_ : GuideKind::Ruler;
        guide.Add(std::move(ruler));
        grab_.ruler = *guide.selected;
        kind_ = guide.kind;
    }
    dragging_ = true;
    if (grab_.ruler >= guide.rulers.size()) {
        return false;   // excluída no meio do arraste
    }
    GuideRuler& ruler = guide.rulers[grab_.ruler];
    if (drawing) {
        Shape(ruler, at, constrain);
    } else {
        DragPart(ruler, at, at - last_, constrain);
    }
    last_ = at;
    return true;
}

bool RulerEdit::Release(StrokeGuide& guide) {
    const bool clicked = !dragging_ && was_selected_ && guide.kind == kind_ && grab_.ruler < guide.rulers.size();
    const bool changed = clicked && ClickCurve(guide.rulers[grab_.ruler]);
    grab_ = Hit{};
    was_selected_ = false;
    return changed;
}

// A régua nova, do lugar do aperto até `at`.
void RulerEdit::Shape(GuideRuler& ruler, Vec2 at, bool constrain) const {
    if (ruler.kind != GuideKind::Ellipse) {
        const Vec2 end = constrain ? SnapRulerAngle(start_, at, kRulerAngleStepDeg) : at;
        ruler.a = start_;
        ruler.b = end;
        if (ruler.kind == GuideKind::Curve) {
            ruler.curve_nodes = {start_, Middle(start_, end), end};
        }
        return;
    }
    Vec2 radii = (at - start_) / 2;
    if (constrain) {
        const double side = std::max(std::abs(radii.x), std::abs(radii.y));
        radii = Vec2(std::copysign(side, radii.x), std::copysign(side, radii.y));
    }
    ruler.ellipse.center = start_ + radii;
    ruler.ellipse.radius_x = std::max(std::abs(radii.x), kMinEllipseRadiusPx);
    ruler.ellipse.radius_y = std::max(std::abs(radii.y), kMinEllipseRadiusPx);
    ruler.ellipse.angle_rad = 0;
}

void RulerEdit::DragPart(GuideRuler& ruler, Vec2 at, Vec2 delta, bool constrain) const {
    switch (grab_.part) {
        case Part::None:
        case Part::New:
            return;
        case Part::StraightEnd: {
            Vec2& moved = grab_.index == 0 ? ruler.a : ruler.b;
            const Vec2 fixed = grab_.index == 0 ? ruler.b : ruler.a;
            moved = constrain ? SnapRulerAngle(fixed, at, kRulerAngleStepDeg) : at;
            return;
        }
        case Part::EllipseCenter:
            ruler.ellipse.center = at;
            return;
        case Part::EllipseRim:
            DragRim(ruler.ellipse, at, constrain);
            return;
        case Part::CurveNode:
            ruler.curve_nodes[grab_.index] = at;
            return;
        case Part::Body:
            // Só a parte do tipo da régua aparece; mover todas não custa e dispensa escolher.
            ruler.a = ruler.a + delta;
            ruler.b = ruler.b + delta;
            ruler.ellipse.center = ruler.ellipse.center + delta;
            for (Vec2& node : ruler.curve_nodes) {
                node = node + delta;
            }
            return;
    }
}

void RulerEdit::DragRim(GuideEllipse& ellipse, Vec2 at, bool constrain) const noexcept {
    const Vec2 arm = (constrain ? SnapRulerAngle(ellipse.center, at, kRulerAngleStepDeg) : at) - ellipse.center;
    const double length = arm.Length();
    if (length < kMinEllipseRadiusPx) {
        return;   // em cima do meio não há direção
    }
    (grab_.index % 2 == 0 ? ellipse.radius_x : ellipse.radius_y) = length;
    ellipse.angle_rad = std::atan2(arm.y, arm.x) - kQuarterTurn * static_cast<double>(grab_.index);
}

bool RulerEdit::ClickCurve(GuideRuler& ruler) const {
    std::vector<Vec2>& nodes = ruler.curve_nodes;
    if (grab_.part == Part::CurveNode && grab_.index > 0 && grab_.index + 1 < nodes.size()) {
        nodes.erase(nodes.begin() + static_cast<std::ptrdiff_t>(grab_.index));
        return true;
    }
    if (ruler.kind == GuideKind::Curve && grab_.part == Part::Body && nodes.size() < kMaxCurveNodes) {
        const GuidePath path = ruler.Path();
        const double along = path.Nearest(start_);
        const size_t before = path.CurveSpanAt(along) + 1;
        nodes.insert(nodes.begin() + static_cast<std::ptrdiff_t>(before), path.At(along));
        return true;
    }
    return false;
}

} // namespace Draw
