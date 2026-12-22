#pragma once

// Desfoque pela placa: a conta de ApplyBlurPixel (brush/brush_tile_stamper_fx.cpp) com os quatro
// vizinhos e o próprio pixel. Programa próprio (sem patch e sem espaço de mistura). Diferença de
// fundo para o processador: lá o carimbo percorre os pixels em ordem e cada um já lê os vizinhos
// de cima e da esquerda alterados neste mesmo carimbo; aqui todos leem a camada como estava antes
// do carimbo (docs/GPU.md, "Desfoque").

#include "gpu_dab_shaders.hpp"

namespace Draw::GpuDab {

inline std::string BlurFragment() {
    std::string body = R"(
uniform ivec2 sheet_size;

// Vizinho em 0–255; fora da folha vale o próprio pixel, como no motor.
vec4 BlurNeighbor(ivec2 at, vec4 self) {
    if (at.x < 0 || at.y < 0 || at.x >= sheet_size.x || at.y >= sheet_size.y) return self;
    return floor(texelFetch(destination, at - destination_origin, 0) * $ChannelMax + $HalfUnit);
}

void main() {
    ivec2 p = ivec2(floor(pixel));
    RequireSelected(p);
    float falloff = DabFalloff(p, pixel);
    vec4 dst = floor(texelFetch(destination, p - destination_origin, 0) * $ChannelMax + $HalfUnit);
    if (dst.a <= 0) discard;
    vec4 around[5] = vec4[5](BlurNeighbor(p + ivec2(0, -1), dst), BlurNeighbor(p + ivec2(0, 1), dst),
                             BlurNeighbor(p + ivec2(-1, 0), dst), BlurNeighbor(p + ivec2(1, 0), dst), dst);
    vec3 total_rgb = vec3(0);
    float total_a = 0;
    float color_weight = 0;
    for (int n = 0; n < 5; ++n) {
        float w = n == 4 ? $BlurCenterWeight : 1.0;
        total_a += around[n].a * w;
        if (around[n].a > 0) {
            float effective = w * around[n].a / $ChannelMax;
            total_rgb += around[n].rgb * effective;
            color_weight += effective;
        }
    }
    if (color_weight <= $MinSignificantAlpha) discard;
    float rate = dab_alpha * falloff * $BlurRateScale;
    vec3 rgb = dst.rgb + (total_rgb / color_weight - dst.rgb) * rate;
    float alpha = dst.a;
    if (!lock_alpha) {
        alpha = Quantize(dst.a + (total_a / $BlurWeightSum - dst.a) * (rate * $BlurAlphaRateScale), DitherUnit(p));
    }
    color = vec4(Quantize(rgb.r, DitherUnit(p)), Quantize(rgb.g, DitherUnit(p)),
                 Quantize(rgb.b, DitherUnit(p)), alpha) / $ChannelMax;
}
)";
    Detail::ReplaceAll(body, "$BlurCenterWeight", Detail::FloatGlsl(kBlurCenterWeight));
    Detail::ReplaceAll(body, "$BlurWeightSum", Detail::FloatGlsl(kBlurWeightSum));
    Detail::ReplaceAll(body, "$BlurRateScale", Detail::FloatGlsl(kBlurRateScale));
    Detail::ReplaceAll(body, "$BlurAlphaRateScale", Detail::FloatGlsl(kBlurAlphaRateScale));
    Detail::ReplaceAll(body, "$MinSignificantAlpha", Detail::FloatGlsl(kMinSignificantAlpha));
    Detail::ReplaceAll(body, "$ChannelMax", Detail::FloatGlsl(kChannelMax));
    Detail::ReplaceAll(body, "$HalfUnit", Detail::FloatGlsl(kHalfUnit));
    return DepositCommonGlsl() + body;
}

} // namespace Draw::GpuDab
