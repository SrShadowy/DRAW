#include "gpu_dab_state.hpp"

#if QT_CONFIG(opengl)
#include "gpu_dab_paint_shader.hpp"

// GpuDabAccelerator::State: os modos de pintura (uma cor por carimbo, sem patch).
// Separado de gpu_dab_state.cpp (teto G5).

namespace Draw {

int GpuDabAccelerator::State::PaintModeOf(const BrushParams& params) noexcept {
    // Pincel que carrega tinta deposita pelo patch, como o dedo, em qualquer dos modos.
    if (UsesCarryInk(params)) {
        return static_cast<int>(GpuDab::PaintMode::None);
    }
    switch (params.mode) {
        case BrushPaintMode::Color:
        case BrushPaintMode::Brush:
        case BrushPaintMode::WaterColor:
            return static_cast<int>(GpuDab::PaintMode::Ink);
        case BrushPaintMode::Marker:
            return static_cast<int>(GpuDab::PaintMode::Marker);
        default:
            return static_cast<int>(GpuDab::PaintMode::None);
    }
}

void GpuDabAccelerator::State::SetPaintInk(Gpu::Uniforms& uniforms, const DabContext& ctx) {
    QOpenGLExtraFunctions* gl = session.Gl();
    const BrushParams& params = *ctx.params;
    const int paint_mode = PaintModeOf(params);
    gl->glUniform1i(uniforms.At("paint_mode"), paint_mode);
    if (paint_mode == static_cast<int>(GpuDab::PaintMode::None)) {
        return;
    }
    // A tinta do carimbo, como o motor a usa em cada caminho: o marcador pinta com a cor ativa; os
    // outros, com o que a ponta carrega (arredondado quando a mistura sai do sRGB, como em
    // StampTile_ColorMix; com as frações quando não sai, como em BlendColorPixelReference).
    const bool marker = params.mode == BrushPaintMode::Marker;
    const bool regular = params.mix_mode == ColorMixMode::Regular;
    const Color32 rounded = marker ? ctx.active_color
                                   : Color32(RoundChannel(ctx.ink_r), RoundChannel(ctx.ink_g),
                                             RoundChannel(ctx.ink_b), ctx.active_color.a);
    const bool keeps_fraction = regular && !marker;
    const float ink_rgb[3] = {keeps_fraction ? static_cast<float>(ctx.ink_r) : static_cast<float>(rounded.r),
                              keeps_fraction ? static_cast<float>(ctx.ink_g) : static_cast<float>(rounded.g),
                              keeps_fraction ? static_cast<float>(ctx.ink_b) : static_cast<float>(rounded.b)};
    MixVector encoded{};
    if (regular) {
        std::copy(std::begin(ink_rgb), std::end(ink_rgb), encoded.begin());
    } else {
        encoded = EncodeMix(params.mix_mode, rounded);
    }
    gl->glUniform3f(uniforms.At("ink_rgb"), ink_rgb[0], ink_rgb[1], ink_rgb[2]);
    gl->glUniform4f(uniforms.At("ink_lo"), encoded[0], encoded[1], encoded[2], encoded[3]);
    gl->glUniform2f(uniforms.At("ink_hi"), encoded[4], encoded[5]);
    gl->glUniform1f(uniforms.At("marker_max_alpha"), static_cast<float>(params.density));
}

} // namespace Draw

#endif // QT_CONFIG(opengl)
