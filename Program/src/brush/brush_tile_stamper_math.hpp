#pragma once

#include "brush_tile_stamper.hpp"
#include "brush_tip.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

inline constexpr double kChannelMax = 255.0;
inline constexpr double kMarkerAlphaScale = 0.45;
inline constexpr double kMinSignificantAlpha = 0.001;
inline constexpr double kMinComposeAlpha = 0.0001;
inline constexpr double kOpaqueAlphaThreshold = 0.999;
inline constexpr double kMinCustomTipFalloff = 0.001;
inline constexpr double kQuantizeExactEpsilon = 1e-5;
inline constexpr double kDitherUnitScale = 1.0 / 65536.0;
inline constexpr uint32_t kDitherLowMask16 = 0xFFFFu;
inline constexpr double kInvChannelMax = 1 / kChannelMax;
// Meio pixel / meia unidade: centro do pixel, arredondamento e centro do intervalo do dither.
inline constexpr double kHalfUnit = 0.5;

// Calcula o intervalo horizontal [out_start_x, out_end_x] tocado pelo círculo do dab na linha atual.
[[nodiscard]] inline bool ComputeCircleRowSpan(const DabContext& ctx,
                                               const TileWorkItem& work,
                                               double dy2,
                                               int32_t& out_start_x,
                                               int32_t& out_end_x) noexcept {
    if (work.fully_inside) {
        out_start_x = work.start_x;
        out_end_x = work.end_x;
        return true;
    }
    const double max_r2 = ctx.params->custom_tip ? (ctx.r_outer2 * 2.0) : ctx.r_outer2;
    if (dy2 > max_r2) {
        return false;
    }
    const double max_dx = std::sqrt(max_r2 - dy2);
    out_start_x = std::max(work.start_x, static_cast<int32_t>(std::ceil(ctx.pos.x - max_dx - 0.5)));
    out_end_x = std::min(work.end_x, static_cast<int32_t>(std::floor(ctx.pos.x + max_dx - 0.5)));
    return out_start_x <= out_end_x;
}

// Calcula a atenuação radial padrão (via LUT pré-computada quando disponível) para um pixel do dab.
[[nodiscard]] inline bool GetFalloff(const DabContext& ctx,
                                     double dx,
                                     double dy2,
                                     double& out_falloff) noexcept {
    const double dist2 = dx * dx + dy2;
    if (dist2 > ctx.r_outer2) {
        return false;
    }
    if (ctx.falloff_lut != nullptr) {
        const int idx = std::min(static_cast<int>(dist2 * ctx.lut_scale), DabContext::kLutSize);
        out_falloff = ctx.falloff_lut[idx];
        return true;
    }
    if (dist2 <= ctx.r_inner2) {
        out_falloff = 1.0;
        return true;
    }
    const double dist = std::sqrt(dist2);
    out_falloff = std::clamp((ctx.r_outer - dist) / ctx.fade_range, 0.0, 1.0);
    return true;
}

// Amostra a ponta customizada rotacionada/achatada no espaço normalizado [-1, 1].
[[nodiscard]] inline bool GetFalloffCustom(const DabContext& ctx,
                                           double dx,
                                           double dy,
                                           double& out_falloff) noexcept {
    const double rx = dx * ctx.cos_ang - dy * ctx.sin_ang;
    const double ry = dx * ctx.sin_ang + dy * ctx.cos_ang;
    const double u = rx * ctx.inv_radius;
    const double v = ry * ctx.inv_radius * ctx.inv_roundness;
    if (u < -1.0 || u > 1.0 || v < -1.0 || v > 1.0) {
        return false;
    }
    out_falloff = ctx.params->custom_tip->Sample(u, v);
    return (out_falloff > kMinCustomTipFalloff);
}

inline constexpr double kCoverageEmpty = 0;
inline constexpr double kCoverageFull = 1;

// F19: textura de padrão no pixel (x, y) do canvas, repetida; aplicada à cobertura da forma.
[[nodiscard]] inline double ApplyTexture(const DabContext& ctx, int32_t x, int32_t y, double coverage) noexcept {
    const BrushTip& texture = *ctx.params->texture;
    const int32_t w = texture.Width();
    const int32_t h = texture.Height();
    x += ctx.texture_dx;
    y += ctx.texture_dy;
    const int32_t tx = ((w & (w - 1)) == 0) ? (x & (w - 1)) : ((x >= 0) ? (x % w) : (((x % w) + w) % w));
    const int32_t ty = ((h & (h - 1)) == 0) ? (y & (h - 1)) : ((y >= 0) ? (y % h) : (((y % h) + h) % h));
    const double m = texture.Mask()[static_cast<size_t>(ty) * static_cast<size_t>(w) + static_cast<size_t>(tx)] *
                     kInvChannelMax;
    if (ctx.params->texture_mode == BrushTextureMode::Subtract) {
        return std::max(kCoverageEmpty, coverage - (m + kCoverageFull - ctx.texture_strength));
    }
    return coverage * m * ctx.texture_strength;
}

// Seleciona o cálculo de queda apropriado (miolo opaco, ponta customizada ou borda radial) e, havendo
// textura (F19), aplica-a no pixel (x, y) do canvas.
[[nodiscard]] inline bool EvaluateDabPixelFalloff(const DabContext& ctx,
                                                  bool fully_inside,
                                                  bool is_custom_tip,
                                                  int32_t x,
                                                  int32_t y,
                                                  double dx,
                                                  double dy,
                                                  double dy2,
                                                  double& out_falloff) noexcept {
    bool inside = true;
    if (fully_inside) {
        out_falloff = 1.0;
    } else if (is_custom_tip) {
        inside = GetFalloffCustom(ctx, dx, dy, out_falloff);
    } else {
        inside = GetFalloff(ctx, dx, dy2, out_falloff);
    }
    if (!inside || !ctx.params->texture) {
        return inside;
    }
    out_falloff = ApplyTexture(ctx, x, y, out_falloff);
    return out_falloff > kCoverageEmpty;
}

[[nodiscard]] inline uint8_t RoundChannel(double val) noexcept {
    return static_cast<uint8_t>(std::clamp(val + 0.5, 0.0, kChannelMax));
}

// Hash espacial-temporal determinístico em (0, 1) por (x, y, dab_index).
// Elimina deadband de quantização 8-bit preservando pontos fixos inteiros exatos.
// A parte de (y, dab_index) não depende de x: os laços por linha calculam a semente uma vez
// (DitherRowSeed) e chamam DabDitherUnitWithRowSeed; DabDitherUnit é a mesma conta de uma vez só.
[[nodiscard]] inline uint32_t DitherRowSeed(int32_t y, uint32_t dab_index) noexcept {
    return (static_cast<uint32_t>(y) * 0x9e3779b9u) ^ (dab_index * 0x85ebca6bu);
}

[[nodiscard]] inline double DabDitherUnitWithRowSeed(int32_t x, uint32_t row_seed) noexcept {
    uint32_t h = (static_cast<uint32_t>(x) * 0x1f1f1f1fu) ^ row_seed;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return (static_cast<double>(h & kDitherLowMask16) + kHalfUnit) * kDitherUnitScale;
}

[[nodiscard]] inline double DabDitherUnit(int32_t x, int32_t y, uint32_t dab_index) noexcept {
    return DabDitherUnitWithRowSeed(x, DitherRowSeed(y, dab_index));
}

// A parte de QuantizeChannel que não depende do dither: quem quantiza o mesmo valor em vários pixels
// (miolo do carimbo sobre cor repetida) prepara uma vez e só aplica o dither de cada pixel.
struct PreparedChannel {
    double clamped = 0;
    uint8_t exact_value = 0;
    bool exact = false;   // valor inteiro: o dither não entra
};

[[nodiscard]] inline PreparedChannel PrepareChannel(double val) noexcept {
    PreparedChannel prepared;
    prepared.clamped = std::clamp(val, 0.0, kChannelMax);
    const int nearest = static_cast<int>(prepared.clamped + kHalfUnit);
    prepared.exact = std::abs(prepared.clamped - static_cast<double>(nearest)) < kQuantizeExactEpsilon;
    prepared.exact_value = static_cast<uint8_t>(nearest);
    return prepared;
}

[[nodiscard]] inline uint8_t QuantizePrepared(const PreparedChannel& prepared, double dither_u) noexcept {
    if (prepared.exact) {
        return prepared.exact_value;
    }
    const int q = static_cast<int>(prepared.clamped + dither_u);
    return static_cast<uint8_t>(q > 255 ? 255 : q);
}

[[nodiscard]] inline uint8_t QuantizeChannel(double val, double dither_u) noexcept {
    return QuantizePrepared(PrepareChannel(val), dither_u);
}

} // namespace Draw
