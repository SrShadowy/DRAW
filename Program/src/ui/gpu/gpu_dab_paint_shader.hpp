#pragma once

// Modos de pintura pela placa: Cor, Pincel, Aquarela e Marcador. É a conta de ApplyInkPixel
// (brush/brush_tile_stamper_mix.cpp), que com a mistura Regular dá a mesma de
// BlendColorPixelReference e de ApplyMarkerPixel. Programa próprio, sem patch; a tinta é uma cor
// só por carimbo, que o motor já entrega com o que a ponta pegou da tela. Ink e Marcador são
// programas separados (o `marker` é constante no texto gerado, não um uniforme de chave).

#include "gpu_dab_shaders.hpp"
#include "../../brush/brush_tile_stamper_math.hpp"

namespace Draw::GpuDab {

// `marker`: Marcador (alfa sobe até a densidade do pincel) em vez de Cor/Pincel/Aquarela.
inline std::string PaintFragment(bool marker) {
    std::string body = R"(
uniform vec3 ink_rgb;               // a tinta do carimbo em 0–255, e a mesma no espaço de mistura
uniform vec4 ink_lo;
uniform vec2 ink_hi;
$MarkerUniform
void main() {
    ivec2 p = ivec2(floor(pixel));
    RequireSelected(p);
    float falloff = DabFalloff(p, pixel);
    float dither = DitherUnit(p);
    vec4 dst = floor(texelFetch(destination, p - destination_origin, 0) * $ChannelMax + $HalfUnit);
    const bool marker = $MarkerFlag;
    float coverage = dab_alpha * falloff;
    // O marcador sem mistura é o único laço do motor que não corta a cobertura mínima.
    if (!(marker && mix_mode == 0) && coverage <= $MinSignificantAlpha) discard;
    float src_a = marker ? coverage * $MarkerAlphaScale : coverage;
    if (dst.a <= 0) {
        if (lock_alpha) discard;
        color = vec4(Quantize(ink_rgb.r, dither), Quantize(ink_rgb.g, dither), Quantize(ink_rgb.b, dither),
                     Quantize(src_a * $ChannelMax, dither)) / $ChannelMax;
        return;
    }
    float t = src_a;
    float out_a = dst.a / $ChannelMax;
$MarkerAlphaBlock
    vec4 lo;
    vec2 hi;
    EncodeMix(dst.rgb, lo, hi);
    lo += (ink_lo - lo) * t;
    hi += (ink_hi - hi) * t;
    vec3 rgb = DecodeMix(lo, hi);
    float alpha = lock_alpha ? dst.a : Quantize(out_a * $ChannelMax, dither);
    color = vec4(Quantize(rgb.r, dither), Quantize(rgb.g, dither), Quantize(rgb.b, dither), alpha) / $ChannelMax;
}
)";
    Detail::ReplaceAll(body, "$MarkerUniform",
                       marker ? std::string_view("uniform float marker_max_alpha;") : std::string_view(""));
    Detail::ReplaceAll(body, "$MarkerFlag", marker ? std::string_view("true") : std::string_view("false"));
    Detail::ReplaceAll(
        body, "$MarkerAlphaBlock",
        marker ? std::string_view(
                     "    if (!lock_alpha && marker) {\n"
                     "        // Marcador: o alfa sobe até a densidade do pincel, sem nunca passar dela.\n"
                     "        if (out_a < marker_max_alpha) out_a += src_a * (marker_max_alpha - out_a);\n"
                     "    } else if (!lock_alpha) {\n"
                     "        out_a = src_a + out_a * (1 - src_a);\n"
                     "        if (out_a <= $MinComposeAlpha) discard;\n"
                     "        t = src_a / out_a;\n"
                     "    }")
               : std::string_view(
                     "    if (!lock_alpha) {\n"
                     "        out_a = src_a + out_a * (1 - src_a);\n"
                     "        if (out_a <= $MinComposeAlpha) discard;\n"
                     "        t = src_a / out_a;\n"
                     "    }"));
    Detail::ReplaceAll(body, "$MarkerAlphaScale", Detail::FloatGlsl(kMarkerAlphaScale));
    Detail::ReplaceAll(body, "$MinComposeAlpha", Detail::FloatGlsl(kMinComposeAlpha));
    Detail::ReplaceAll(body, "$MinSignificantAlpha", Detail::FloatGlsl(kMinSignificantAlpha));
    Detail::ReplaceAll(body, "$ChannelMax", Detail::FloatGlsl(kChannelMax));
    Detail::ReplaceAll(body, "$HalfUnit", Detail::FloatGlsl(kHalfUnit));
    return DepositCommonGlsl() + MixSpaceGlsl() + body;
}

} // namespace Draw::GpuDab
