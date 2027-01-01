#include "guide_path_edit.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>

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

void GuidePathEdit::Press(const StrokeGuide& guide, Vec2 at, double hit) {
    kind_ = guide.kind;
    start_ = at;
    last_ = at;
    dragging_ = false;
    grab_ = Grab::New;
    if (!guide.Snaps()) {
        return;
    }
    const auto grab_nearest = [&](const auto& handles, Grab grab) {
        double best = hit;
        for (size_t i = 0; i < handles.size(); ++i) {
            const double distance = Distance(handles[i], at);
            if (distance <= best) {
                best = distance;
                index_ = i;
                grab_ = grab;
            }
        }
    };
    if (kind_ == GuideKind::Ellipse) {
        grab_nearest(EllipseRimHandles(guide.ellipse), Grab::EllipseRim);
        if (grab_ == Grab::New && Distance(guide.ellipse.center, at) <= hit) {
            grab_ = Grab::EllipseCenter;
        }
    } else {
        grab_nearest(guide.curve_nodes, Grab::CurveNode);
    }
    if (grab_ == Grab::New) {
        const GuidePath path = guide.Path();
        if (Distance(path.At(path.Nearest(at)), at) <= hit) {
            grab_ = Grab::Body;
        }
    }
}

bool GuidePathEdit::Move(StrokeGuide& guide, Vec2 at, double slack, bool constrain) {
    if (grab_ == Grab::None || guide.kind != kind_) {
        return false;   // o tipo da guia mudou no meio do arraste
    }
    if (!dragging_ && Distance(start_, at) < slack) {
        return false;
    }
    dragging_ = true;
    const Vec2 delta = at - last_;
    last_ = at;
    switch (grab_) {
        case Grab::None:
            return false;
        case Grab::New:
            DrawNew(guide, at, constrain);
            break;
        case Grab::EllipseCenter:
            guide.ellipse.center = at;
            break;
        case Grab::EllipseRim:
            DragRim(guide.ellipse, at, constrain);
            break;
        case Grab::CurveNode:
            guide.curve_nodes[index_] = at;
            break;
        case Grab::Body:
            if (kind_ == GuideKind::Ellipse) {
                guide.ellipse.center = guide.ellipse.center + delta;
                break;
            }
            for (Vec2& node : guide.curve_nodes) {
                node = node + delta;
            }
            break;
    }
    return true;
}

bool GuidePathEdit::Release(StrokeGuide& guide) {
    const bool clicked = !dragging_ && guide.kind == kind_ && kind_ == GuideKind::Curve;
    const bool changed = clicked && ClickCurve(guide);
    grab_ = Grab::None;
    return changed;
}

void GuidePathEdit::DrawNew(StrokeGuide& guide, Vec2 at, bool constrain) const {
    if (kind_ == GuideKind::Curve) {
        const Vec2 end = constrain ? SnapRulerAngle(start_, at, kRulerAngleStepDeg) : at;
        guide.curve_nodes = {start_, Middle(start_, end), end};
        return;
    }
    Vec2 radii = (at - start_) / 2;
    if (constrain) {
        const double side = std::max(std::abs(radii.x), std::abs(radii.y));
        radii = Vec2(std::copysign(side, radii.x), std::copysign(side, radii.y));
    }
    guide.ellipse.center = start_ + radii;
    guide.ellipse.radius_x = std::max(std::abs(radii.x), kMinEllipseRadiusPx);
    guide.ellipse.radius_y = std::max(std::abs(radii.y), kMinEllipseRadiusPx);
    guide.ellipse.angle_rad = 0;
    guide.has_ellipse = true;
}

void GuidePathEdit::DragRim(GuideEllipse& ellipse, Vec2 at, bool constrain) const noexcept {
    const Vec2 arm = (constrain ? SnapRulerAngle(ellipse.center, at, kRulerAngleStepDeg) : at) - ellipse.center;
    const double length = arm.Length();
    if (length < kMinEllipseRadiusPx) {
        return;   // em cima do meio não há direção
    }
    (index_ % 2 == 0 ? ellipse.radius_x : ellipse.radius_y) = length;
    ellipse.angle_rad = std::atan2(arm.y, arm.x) - kQuarterTurn * static_cast<double>(index_);
}

bool GuidePathEdit::ClickCurve(StrokeGuide& guide) const {
    std::vector<Vec2>& nodes = guide.curve_nodes;
    if (grab_ == Grab::CurveNode && index_ > 0 && index_ + 1 < nodes.size()) {
        nodes.erase(nodes.begin() + static_cast<std::ptrdiff_t>(index_));
        return true;
    }
    if (grab_ == Grab::Body && nodes.size() < kMaxCurveNodes) {
        const GuidePath path = guide.Path();
        const double along = path.Nearest(start_);
        const size_t before = path.CurveSpanAt(along) + 1;
        nodes.insert(nodes.begin() + static_cast<std::ptrdiff_t>(before), path.At(along));
        return true;
    }
    return false;
}

} // namespace Draw
