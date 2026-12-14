#include "pressure_curve.hpp"

#include <cmath>
#include <cstddef>
#include <iterator>

namespace Draw {

namespace {

// Pontos dos presets em porcentagem (x, y): Suave levanta o começo, Firme o abaixa.
constexpr double kPercent = 100;
constexpr int kSoftPercent[][2] = {{0, 0}, {20, 45}, {50, 78}, {100, 100}};
constexpr int kFirmPercent[][2] = {{0, 0}, {50, 22}, {80, 55}, {100, 100}};

template <size_t N>
std::vector<CurvePoint> FromPercent(const int (&points)[N][2]) {
    std::vector<CurvePoint> curve;
    curve.reserve(N);
    for (const auto& p : points) {
        curve.push_back(CurvePoint{p[0] / kPercent, p[1] / kPercent});
    }
    return curve;
}

bool InUnit(double v) noexcept {
    return std::isfinite(v) && v >= 0 && v <= 1;
}

} // namespace

std::vector<CurvePoint> DefaultPressureCurve() {
    return {{0, 0}, {1, 1}};
}

bool IsDefaultPressureCurve(const std::vector<CurvePoint>& curve) noexcept {
    return curve.size() == kMinCurvePoints && curve.front() == CurvePoint{0, 0} &&
           curve.back() == CurvePoint{1, 1};
}

bool IsValidPressureCurve(const std::vector<CurvePoint>& curve) noexcept {
    if (curve.size() < kMinCurvePoints || curve.size() > kMaxCurvePoints) {
        return false;
    }
    if (curve.front().x != 0 || curve.back().x != 1) {
        return false;
    }
    for (size_t i = 0; i < curve.size(); ++i) {
        if (!InUnit(curve[i].x) || !InUnit(curve[i].y) || (i > 0 && curve[i].x < curve[i - 1].x)) {
            return false;
        }
    }
    return true;
}

double ApplyPressureCurve(const std::vector<CurvePoint>& curve, double pressure) noexcept {
    if (IsDefaultPressureCurve(curve)) {
        return pressure;
    }
    return EvaluateCurve(curve, pressure);
}

std::vector<CurvePoint> PressurePresetCurve(PressurePreset preset) {
    switch (preset) {
        case PressurePreset::Soft: return FromPercent(kSoftPercent);
        case PressurePreset::Firm: return FromPercent(kFirmPercent);
        case PressurePreset::Linear: break;
    }
    return DefaultPressureCurve();
}

} // namespace Draw
