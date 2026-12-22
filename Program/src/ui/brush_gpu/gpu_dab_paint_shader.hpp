#pragma once

// Modos de pintura pela placa: Cor, Pincel, Aquarela e Marcador. É a conta de ApplyInkPixel
// (brush/brush_tile_stamper_mix.cpp), que com a mistura Regular dá a mesma de
// BlendColorPixelReference e de ApplyMarkerPixel. Não usa o patch: a tinta é uma cor só por
// carimbo, que o motor já entrega com o que a ponta pegou da tela. O acelerador só aceita esses
// modos com mistura de pigmento ou perceptual (com a Regular o processador é mais rápido), mas a
// conta cobre as três.

#include "gpu_dab_shaders.hpp"
#include "../../brush/brush_tile_stamper_math.hpp"

namespace Draw::GpuDab {

// O valor do uniforme `paint_mode`.
enum class PaintMode : int {
    None = 0,     // dedo ou desfoque: o depósito segue pelo patch ou pelos vizinhos
    Ink = 1,      // Cor, Pincel e Aquarela
    Marker = 2,
};

// Vai depois de DepositFragmentMain(), que declara PaintPixel e define Quantize, e do espaço de
// mistura, que define EncodeMix e DecodeMix.
inline std::string PaintGlsl() {
    std::string glsl = R"(
vec4 PaintPixel(ivec2 p, float falloff, float dither) {
    vec4 dst = floor(texelFetch(destination, p - destination_origin, 0) * $ChannelMax + $HalfUnit);
    bool marker = paint_mode == 2;
    float coverage = dab_alpha * falloff;
    // O marcador sem mistura é o único laço do motor que não corta a cobertura mínima.
    if (!(marker && mix_mode == 0) && coverage <= $MinSignificantAlpha) discard;
    float src_a = marker ? coverage * $MarkerAlphaScale : coverage;
    if (dst.a <= 0) {
        if (lock_alpha) discard;
        return vec4(Quantize(ink_rgb.r, dither), Quantize(ink_rgb.g, dither), Quantize(ink_rgb.b, dither),
                    Quantize(src_a * $ChannelMax, dither));
    }
    float t = src_a;
    float out_a = dst.a / $ChannelMax;
    if (!lock_alpha && marker) {
        // Marcador: o alfa sobe até a densidade do pincel, sem nunca passar dela.
        if (out_a < marker_max_alpha) out_a += src_a * (marker_max_alpha - out_a);
    } else if (!lock_alpha) {
        out_a = src_a + out_a * (1 - src_a);
        if (out_a <= $MinComposeAlpha) discard;
        t = src_a / out_a;
    }
    vec4 lo;
    vec2 hi;
    EncodeMix(dst.rgb, lo, hi);
    lo += (ink_lo - lo) * t;
    hi += (ink_hi - hi) * t;
    vec3 rgb = DecodeMix(lo, hi);
    float alpha = lock_alpha ? dst.a : Quantize(out_a * $ChannelMax, dither);
    return vec4(Quantize(rgb.r, dither), Quantize(rgb.g, dither), Quantize(rgb.b, dither), alpha);
}
)";
    Detail::ReplaceAll(glsl, "$MarkerAlphaScale", Detail::FloatGlsl(kMarkerAlphaScale));
    Detail::ReplaceAll(glsl, "$MinComposeAlpha", Detail::FloatGlsl(kMinComposeAlpha));
    Detail::ReplaceAll(glsl, "$MinSignificantAlpha", Detail::FloatGlsl(kMinSignificantAlpha));
    Detail::ReplaceAll(glsl, "$ChannelMax", Detail::FloatGlsl(kChannelMax));
    Detail::ReplaceAll(glsl, "$HalfUnit", Detail::FloatGlsl(kHalfUnit));
    return glsl;
}

} // namespace Draw::GpuDab
