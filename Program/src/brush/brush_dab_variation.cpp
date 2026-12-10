#include "brush_dab_variation.hpp"
#include <algorithm>
#include <bit>
#include <cmath>

namespace Draw {
namespace {

// SplitMix64 (Steele, Lea e Flood, 2014): constantes do algoritmo publicado.
constexpr uint64_t kSplitMixIncrement = 0x9E3779B97F4A7C15ull;
constexpr uint64_t kSplitMixMul1 = 0xBF58476D1CE4E5B9ull;
constexpr uint64_t kSplitMixMul2 = 0x94D049BB133111EBull;
constexpr int kSplitMixShift1 = 30;
constexpr int kSplitMixShift2 = 27;
constexpr int kSplitMixShift3 = 31;
constexpr int kUnitMantissaBits = 53;
constexpr int kUnitDiscardBits = 64 - kUnitMantissaBits;
constexpr int kHalf = 2;
constexpr double kUnitLow = 0;
constexpr double kUnitHigh = 1;

uint64_t Mix(uint64_t z) noexcept {
    z = (z ^ (z >> kSplitMixShift1)) * kSplitMixMul1;
    z = (z ^ (z >> kSplitMixShift2)) * kSplitMixMul2;
    return z ^ (z >> kSplitMixShift3);
}

} // namespace

double ClampedPressure(double pressure) noexcept {
    return std::clamp(pressure, 0.0, 1.0);
}

double PressureRatio(double min_ratio, double pressure) noexcept {
    return min_ratio + (1.0 - min_ratio) * ClampedPressure(pressure);
}

double PressureDiameter(const BrushParams& params, double pressure) noexcept {
    return params.size * PressureRatio(params.min_size_ratio, pressure);
}

uint64_t DabRng::Next() noexcept {
    state_ += kSplitMixIncrement;
    return Mix(state_);
}

double DabRng::Unit() noexcept {
    return std::ldexp(static_cast<double>(Next() >> kUnitDiscardBits), -kUnitMantissaBits);
}

uint64_t StrokeSeed(const StrokePoint& first) noexcept {
    uint64_t seed = Mix(std::bit_cast<uint64_t>(first.pos.x));
    seed = Mix(seed ^ std::bit_cast<uint64_t>(first.pos.y));
    return Mix(seed ^ std::bit_cast<uint64_t>(first.pressure));
}

bool HasDabVariation(const BrushParams& params) noexcept {
    if (params.mode == BrushPaintMode::Smudge) return false;
    return params.scatter > 0 || DabCountOf(params) > 1 || params.size_jitter > 0 ||
           params.opacity_jitter > 0 || params.rotation_jitter_deg > 0 || params.tip_frames.size() > 1 ||
           (HasColorJitter(params) && !params.color_jitter_per_stroke);
}

int DabCountOf(const BrushParams& params) noexcept {
    return std::clamp(params.dab_count, 1, kMaxDabCount);
}

void DrawColorJitter(DabRng& rng, const BrushParams& params, DabVariation& v) noexcept {
    const auto spread = [&rng](double amount) { return (rng.Unit() * 2 - kUnitHigh) * amount; };
    v.has_color = true;
    v.hue_deg = spread(std::clamp(params.color_hue_jitter_deg, kUnitLow, kMaxHueJitterDeg));
    v.saturation = spread(std::clamp(params.color_saturation_jitter, kUnitLow, kUnitHigh));
    v.value = spread(std::clamp(params.color_value_jitter, kUnitLow, kUnitHigh));
}

DabVariation DrawDabVariation(DabRng& rng, const BrushParams& params, double diameter) noexcept {
    // Ordem fixa dos 5 sorteios: ângulo e raio do espalhamento, tamanho, opacidade, rotação; o
    // quadro usa um 6º só quando há quadros (não muda a sequência dos pincéis sem .gih).
    const double scatter_turn = rng.Unit();
    const double scatter_radius = rng.Unit();
    const double size_draw = rng.Unit();
    const double alpha_draw = rng.Unit();
    const double rotation_draw = rng.Unit();

    DabVariation v;
    const double reach =
        std::clamp(params.scatter, kUnitLow, static_cast<double>(kMaxScatterDiameters)) * diameter;
    const double radius = reach * std::sqrt(scatter_radius);   // uniforme no disco
    const double turn = kHalf * kPi * scatter_turn;
    v.offset = Vec2(radius * std::cos(turn), radius * std::sin(turn));
    v.size_scale = kUnitHigh - std::clamp(params.size_jitter, kUnitLow, kUnitHigh) * size_draw;
    v.alpha_scale = kUnitHigh - std::clamp(params.opacity_jitter, kUnitLow, kUnitHigh) * alpha_draw;
    const double rotation_span =
        std::clamp(params.rotation_jitter_deg, kUnitLow, static_cast<double>(kMaxRotationJitterDeg));
    v.angle_rad = DegToRad((rotation_draw - kUnitHigh / kHalf) * rotation_span);
    if (params.tip_frames.size() > 1 && params.tip_frame_order == TipFrameOrder::Random) {
        v.frame = static_cast<std::size_t>(rng.Next() % params.tip_frames.size());
    }
    // Bloco 4: 3 sorteios a mais, só com variação de cor por carimbo (os outros pincéis seguem com a
    // mesma sequência de antes).
    if (HasColorJitter(params) && !params.color_jitter_per_stroke) {
        DrawColorJitter(rng, params, v);
    }
    return v;
}

} // namespace Draw
