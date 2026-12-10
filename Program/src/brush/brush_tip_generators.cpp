#include "brush_tip_generators.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Draw {

namespace {

constexpr int kMaxValue = 255;
constexpr double kHalf = static_cast<double>(1) / 2;

// Hash inteiro (semente, x, y, canal) -> [0, 1).
double Hash01(uint32_t seed, int x, int y, uint32_t channel) {
    uint32_t h = seed * 0x9E3779B1u ^ static_cast<uint32_t>(x) * 0x85EBCA77u ^
                 static_cast<uint32_t>(y) * 0xC2B2AE3Du ^ channel * 0x27D4EB2Fu;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return (h & 0xFFFFFFu) / static_cast<double>(0x1000000u);
}

// Borda: 1 até a parte dura (dist ≤ hardness), cai até 0 em dist = 1; `aa` = 1 px em unidades.
double Falloff(double dist, double hardness, double aa) {
    const double soft = std::max(1 - hardness, aa);
    return std::clamp<double>((1 - dist) / soft, 0, 1);
}

// Pétalas: dobra o ângulo num setor de 2π / spikes e mede a forma dentro dele.
void FoldSpikes(double& x, double& y, int spikes) {
    if (spikes <= kMinTipSpikes) {
        return;
    }
    const double sector = 2 * std::numbers::pi / spikes;
    const double r = std::hypot(x, y);
    double a = std::atan2(y, x);
    a = std::fmod(a + sector / 2, sector);
    if (a < 0) {
        a += sector;
    }
    a -= sector / 2;
    x = r * std::cos(a);
    y = r * std::sin(a);
}

double ShapeValue(const TipRecipe& r, double x, double y, double aa) {
    FoldSpikes(x, y, r.spikes);
    const double ratio = std::clamp<double>(r.ratio, aa, 1);
    const double ax = std::abs(x);
    const double ay = std::abs(y) / ratio;
    if (r.shape == TipShape::Rectangle) {
        return Falloff(ax, r.hardness_h, aa) * Falloff(ay, r.hardness_v, aa / ratio);
    }
    const double dist = std::hypot(ax, ay);
    if (dist <= 0) {
        return 1;
    }
    // Dureza da borda pelo ângulo: horizontal no eixo x, vertical no eixo y.
    const double c = ax / dist;
    const double hardness = r.hardness_h * c * c + r.hardness_v * (1 - c * c);
    return Falloff(dist, hardness, aa);
}

} // namespace

std::vector<uint8_t> GenerateProceduralTip(const TipRecipe& recipe, int frame) {
    if (recipe.source != TipSource::Procedural || recipe.size <= 0) {
        return {};
    }
    const int n = recipe.size;
    const double aa = static_cast<double>(2) / n;   // 1 px em coordenadas [-1, 1]
    const uint32_t seed = recipe.seed + static_cast<uint32_t>(std::max(0, frame));
    std::vector<uint8_t> out(static_cast<size_t>(n) * n);
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            const double nx = (x + kHalf) * 2 / n - 1;
            const double ny = (y + kHalf) * 2 / n - 1;
            double v = ShapeValue(recipe, nx, ny, aa);
            if (v > 0 && Hash01(seed, x, y, 1) >= std::clamp<double>(recipe.density, 0, 1)) {
                v = 0;   // densidade: o pixel some
            }
            v *= 1 - std::clamp<double>(recipe.randomness, 0, 1) * Hash01(seed, x, y, 2);
            out[static_cast<size_t>(y) * n + x] = static_cast<uint8_t>(std::lround(v * kMaxValue));
        }
    }
    return out;
}

} // namespace Draw
