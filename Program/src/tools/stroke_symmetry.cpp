#include "stroke_symmetry.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr int kQuarterTurns = 4;

SymmetryCopy MirrorAcrossVerticalAxis() noexcept {
    return SymmetryCopy{-1, 0, 0, 1, true, kPi * 0.5};
}

SymmetryCopy MirrorAcrossHorizontalAxis() noexcept {
    return SymmetryCopy{1, 0, 0, -1, true, 0};
}

// Espelho numa linha pelo centro, no ângulo `axis_rad`. Linha a um múltiplo de 45° usa
// coeficientes exatos (0 e ±1), como os espelhos de eixo alinhado.
SymmetryCopy MirrorAcross(double axis_rad) noexcept {
    constexpr double kExactAngleEpsilon = 1e-9;
    double cos_2 = std::cos(2 * axis_rad);
    double sin_2 = std::sin(2 * axis_rad);
    const double eighths = axis_rad / (kPi / kQuarterTurns);   // ângulo em passos de 45°
    if (std::abs(eighths - std::round(eighths)) < kExactAngleEpsilon) {
        constexpr double kCos[kQuarterTurns] = {1, 0, -1, 0};
        constexpr double kSin[kQuarterTurns] = {0, 1, 0, -1};
        const int doubled = ((static_cast<int>(std::lround(eighths)) % kQuarterTurns) + kQuarterTurns) % kQuarterTurns;
        cos_2 = kCos[doubled];
        sin_2 = kSin[doubled];
    }
    return SymmetryCopy{cos_2, sin_2, sin_2, -cos_2, true, axis_rad};
}

// Giro de `step` partes de uma volta dividida em `count`.
SymmetryCopy Rotation(int step, int count) noexcept {
    const double angle = 2 * kPi * step / count;
    double cos_a = std::cos(angle);
    double sin_a = std::sin(angle);
    if ((kQuarterTurns * step) % count == 0) {
        // Quarto de volta exato: 0 e ±1, para o ponto girado cair na mesma grade do original.
        constexpr double kCos[kQuarterTurns] = {1, 0, -1, 0};
        constexpr double kSin[kQuarterTurns] = {0, 1, 0, -1};
        const int quarter = (kQuarterTurns * step / count) % kQuarterTurns;
        cos_a = kCos[quarter];
        sin_a = kSin[quarter];
    }
    return SymmetryCopy{cos_a, -sin_a, sin_a, cos_a, false, angle};
}

} // namespace

Vec2 SymmetryCopy::Apply(Vec2 point, Vec2 center) const noexcept {
    const Vec2 d = point - center;
    return Vec2(center.x + m00 * d.x + m01 * d.y, center.y + m10 * d.x + m11 * d.y);
}

double SymmetryCopy::ApplyAzimuth(double azimuth_rad) const noexcept {
    return reflects ? 2 * angle_rad - azimuth_rad : azimuth_rad + angle_rad;
}

double SymmetryCopy::ApplyTipAngleDeg(double tip_angle_deg, bool follows_direction) const noexcept {
    if (follows_direction) {
        return reflects ? -tip_angle_deg : tip_angle_deg;
    }
    const double angle_deg = RadToDeg(angle_rad);
    return reflects ? 2 * angle_deg - tip_angle_deg : tip_angle_deg + angle_deg;
}

int ClampRadialCount(int count) noexcept {
    return std::clamp(count, kMinRadialCount, kMaxRadialCount);
}

int ClampFreeLineCount(int count) noexcept {
    return std::clamp(count, kMinFreeLineCount, kMaxFreeLineCount);
}

double SymmetrySettings::LineAngle(int index) const noexcept {
    return axis_angle_rad + kPi * index / ClampFreeLineCount(line_count);
}

std::vector<SymmetryCopy> SymmetryCopies(const SymmetrySettings& settings) {
    std::vector<SymmetryCopy> copies;
    switch (settings.mode) {
        case SymmetryMode::Off:
            break;
        case SymmetryMode::LeftRight:
            copies.push_back(MirrorAcrossVerticalAxis());
            break;
        case SymmetryMode::TopBottom:
            copies.push_back(MirrorAcrossHorizontalAxis());
            break;
        case SymmetryMode::Quadrants:
            copies.push_back(MirrorAcrossVerticalAxis());
            copies.push_back(MirrorAcrossHorizontalAxis());
            copies.push_back(Rotation(1, 2));   // os dois espelhos juntos = meia volta
            break;
        case SymmetryMode::Radial: {
            const int count = ClampRadialCount(settings.radial_count);
            for (int step = 1; step < count; ++step) {
                copies.push_back(Rotation(step, count));
            }
            break;
        }
        case SymmetryMode::FreeLines: {
            // N linhas de espelho pelo centro: um espelho por linha e, entre eles, os giros que
            // dois espelhos juntos produzem (N = 1 é um espelho só).
            const int lines = ClampFreeLineCount(settings.line_count);
            for (int line = 0; line < lines; ++line) {
                copies.push_back(MirrorAcross(settings.LineAngle(line)));
            }
            for (int step = 1; step < lines; ++step) {
                copies.push_back(Rotation(step, lines));
            }
            break;
        }
    }
    return copies;
}

} // namespace Draw
