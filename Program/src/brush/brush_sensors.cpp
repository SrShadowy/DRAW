#include "brush_sensors.hpp"

#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr double kFullTurnDeg = 360;

double InputValue(const SensorInputs& in, SensorInput input) noexcept {
    switch (input) {
        case SensorInput::Pressure: return in.pressure;
        case SensorInput::Tilt: return in.tilt;
        case SensorInput::Speed: return in.speed;
        case SensorInput::Distance: return in.distance;
        case SensorInput::Direction: return in.direction;
        case SensorInput::Random: return in.random;
    }
    return 0;
}

bool InUnit(double v) noexcept {
    return std::isfinite(v) && v >= 0 && v <= 1;
}

} // namespace

double EvaluateCurve(const std::vector<CurvePoint>& curve, double x) noexcept {
    x = std::clamp<double>(x, 0, 1);
    if (curve.empty()) {
        return x;
    }
    if (x <= curve.front().x) {
        return curve.front().y;
    }
    for (size_t i = 1; i < curve.size(); ++i) {
        const CurvePoint& a = curve[i - 1];
        const CurvePoint& b = curve[i];
        if (x <= b.x) {
            const double span = b.x - a.x;
            return span > 0 ? a.y + (b.y - a.y) * (x - a.x) / span : b.y;
        }
    }
    return curve.back().y;
}

SensorFactors EvaluateSensors(const std::vector<SensorLink>& links, const SensorInputs& in) noexcept {
    SensorFactors f;
    for (const SensorLink& link : links) {
        const double v = EvaluateCurve(link.curve, InputValue(in, link.input));
        switch (link.target) {
            case SensorTarget::Size: f.size *= v; break;
            case SensorTarget::Opacity: f.opacity *= v; break;
            case SensorTarget::Rotation: f.rotation_deg += v * kFullTurnDeg; break;
            case SensorTarget::Scatter: f.scatter *= v; break;
            case SensorTarget::Hardness: f.hardness *= v; break;
            case SensorTarget::TextureStrength: f.texture *= v; break;
            case SensorTarget::Hue: f.hue_deg += v * kFullTurnDeg; break;
        }
    }
    return f;
}

bool IsValidSensorList(const std::vector<SensorLink>& links) noexcept {
    if (links.size() > kMaxSensorLinks) {
        return false;
    }
    for (const SensorLink& link : links) {
        if (static_cast<uint8_t>(link.target) > kMaxSensorTarget || static_cast<uint8_t>(link.input) > kMaxSensorInput ||
            link.curve.size() < kMinCurvePoints || link.curve.size() > kMaxCurvePoints) {
            return false;
        }
        for (size_t i = 0; i < link.curve.size(); ++i) {
            const CurvePoint& p = link.curve[i];
            if (!InUnit(p.x) || !InUnit(p.y) || (i > 0 && p.x < link.curve[i - 1].x)) {
                return false;
            }
        }
    }
    return true;
}

} // namespace Draw
