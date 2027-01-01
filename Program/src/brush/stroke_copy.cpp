#include "stroke_copy.hpp"
#include <cmath>

namespace Draw {

namespace {

constexpr double kFullTurnDeg = 360;

// Ângulo em [-pi, pi], a faixa de StrokePoint::azimuth.
[[nodiscard]] double WrapAngle(double angle_rad) noexcept {
    return std::atan2(std::sin(angle_rad), std::cos(angle_rad));
}

[[nodiscard]] double WrapDegrees(double angle_deg) noexcept {
    const double wrapped = std::fmod(angle_deg, kFullTurnDeg);
    return wrapped < 0 ? wrapped + kFullTurnDeg : wrapped;
}

} // namespace

Vec2 StrokeCopy::Apply(Vec2 point, Vec2 center) const noexcept {
    const Vec2 d = point - center;
    return Vec2(center.x + m00 * d.x + m01 * d.y, center.y + m10 * d.x + m11 * d.y) + offset;
}

double StrokeCopy::ApplyAzimuth(double azimuth_rad) const noexcept {
    return reflects ? 2 * angle_rad - azimuth_rad : azimuth_rad + angle_rad;
}

double StrokeCopy::ApplyTipAngleDeg(double tip_angle_deg, bool follows_direction) const noexcept {
    if (follows_direction) {
        return reflects ? -tip_angle_deg : tip_angle_deg;
    }
    const double angle_deg = RadToDeg(angle_rad);
    return reflects ? 2 * angle_deg - tip_angle_deg : tip_angle_deg + angle_deg;
}

StrokePoint StrokeCopy::MapPoint(const StrokePoint& point, Vec2 center) const noexcept {
    StrokePoint mapped = point;
    mapped.pos = Apply(point.pos, center);
    if (point.tilt != 0) {   // caneta em pé não tem direção: o azimute fica como veio
        mapped.azimuth = WrapAngle(ApplyAzimuth(point.azimuth));
    }
    return mapped;
}

BrushParams StrokeCopy::MapParams(const BrushParams& params) const {
    BrushParams mapped = params;
    mapped.tip_angle_deg = WrapDegrees(ApplyTipAngleDeg(params.tip_angle_deg, params.follow_direction));
    return mapped;
}

} // namespace Draw
