#include "color_lab.hpp"

#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr double kChannelMax = 255;

// Curva do sRGB (IEC 61966-2-1).
constexpr double kSrgbLinearLimit = 0.04045;
constexpr double kLinearSrgbLimit = 0.0031308;
constexpr double kSrgbSlope = 12.92;
constexpr double kSrgbOffset = 0.055;
constexpr double kSrgbGamma = 2.4;

// sRGB linear ↔ XYZ já adaptado ao D50 (Bradford), e o branco D50.
constexpr double kRgbToXyz[3][3] = {{0.4360747, 0.3850649, 0.1430804},
                                    {0.2225045, 0.7168786, 0.0606169},
                                    {0.0139322, 0.0971045, 0.7141733}};
constexpr double kXyzToRgb[3][3] = {{3.1338561, -1.6168667, -0.4906146},
                                    {-0.9787684, 1.9161415, 0.0334540},
                                    {0.0719453, -0.2289914, 1.4052427}};
constexpr double kWhite[3] = {0.96422, 1.0, 0.82521};

// Curva do Lab (CIE): raiz cúbica, com um trecho reto perto do preto.
constexpr double kLabEpsilon = 216.0 / 24389.0;
constexpr double kLabKappa = 24389.0 / 27.0;
constexpr double kLabScaleL = 116;
constexpr double kLabOffsetL = 16;
constexpr double kLabScaleA = 500;
constexpr double kLabScaleB = 200;

[[nodiscard]] double ToLinear(double c) noexcept {
    return c <= kSrgbLinearLimit ? c / kSrgbSlope : std::pow((c + kSrgbOffset) / (1 + kSrgbOffset), kSrgbGamma);
}

[[nodiscard]] double FromLinear(double c) noexcept {
    return c <= kLinearSrgbLimit ? c * kSrgbSlope : (1 + kSrgbOffset) * std::pow(c, 1 / kSrgbGamma) - kSrgbOffset;
}

[[nodiscard]] double LabCurve(double t) noexcept {
    return t > kLabEpsilon ? std::cbrt(t) : (kLabKappa * t + kLabOffsetL) / kLabScaleL;
}

[[nodiscard]] double LabCurveInverse(double f) noexcept {
    const double cube = f * f * f;
    return cube > kLabEpsilon ? cube : (kLabScaleL * f - kLabOffsetL) / kLabKappa;
}

[[nodiscard]] double Row(const double (&row)[3], const double (&v)[3]) noexcept {
    return row[0] * v[0] + row[1] * v[1] + row[2] * v[2];
}

[[nodiscard]] uint8_t ToChannel(double linear) noexcept {
    const double value = FromLinear(std::clamp(linear, 0.0, 1.0)) * kChannelMax;
    return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0, kChannelMax)));
}

} // namespace

LabColor LabFromColor(Color32 color) noexcept {
    const double rgb[3] = {ToLinear(color.r / kChannelMax), ToLinear(color.g / kChannelMax),
                           ToLinear(color.b / kChannelMax)};
    const double fx = LabCurve(Row(kRgbToXyz[0], rgb) / kWhite[0]);
    const double fy = LabCurve(Row(kRgbToXyz[1], rgb) / kWhite[1]);
    const double fz = LabCurve(Row(kRgbToXyz[2], rgb) / kWhite[2]);
    return {kLabScaleL * fy - kLabOffsetL, kLabScaleA * (fx - fy), kLabScaleB * (fy - fz)};
}

Color32 ColorFromLab(const LabColor& lab) noexcept {
    const double fy = (lab.l + kLabOffsetL) / kLabScaleL;
    const double xyz[3] = {LabCurveInverse(fy + lab.a / kLabScaleA) * kWhite[0], LabCurveInverse(fy) * kWhite[1],
                           LabCurveInverse(fy - lab.b / kLabScaleB) * kWhite[2]};
    return Color32(ToChannel(Row(kXyzToRgb[0], xyz)), ToChannel(Row(kXyzToRgb[1], xyz)),
                   ToChannel(Row(kXyzToRgb[2], xyz)), static_cast<uint8_t>(kChannelMax));
}

} // namespace Draw
