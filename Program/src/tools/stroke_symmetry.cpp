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

int ClampRadialCount(int count) noexcept {
    return std::clamp(count, kMinRadialCount, kMaxRadialCount);
}

int ClampFreeLineCount(int count) noexcept {
    return std::clamp(count, kMinFreeLineCount, kMaxFreeLineCount);
}

double SymmetrySettings::LineAngle(int index) const noexcept {
    return axis_angle_rad + kPi * index / ClampFreeLineCount(line_count);
}

double MirrorLine::DistanceTo(Vec2 p) const noexcept {
    return std::abs(std::cos(angle_rad) * (p.y - at.y) - std::sin(angle_rad) * (p.x - at.x));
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
        case SymmetryMode::LooseLines:
            // Cada linha espelha só o traço original: N linhas são N cópias. O espelho é calculado em
            // torno do centro comum, e o deslocamento leva o resultado para a linha de verdade.
            for (size_t i = 0; i < std::min(settings.loose_lines.size(), kMaxLooseLines); ++i) {
                const MirrorLine& line = settings.loose_lines[i];
                SymmetryCopy copy = MirrorAcross(line.angle_rad);
                copy.offset = line.at - copy.Apply(line.at, settings.center);
                copies.push_back(copy);
            }
            break;
    }
    return copies;
}

} // namespace Draw
