#pragma once

// Mistura dentro da ponta pela placa (o que SmudgeMixPatch::MixAcrossTip faz no processador,
// brush/smudge_tip_mix.cpp): a tinta que a ponta carrega é somada por redução em níveis até uma
// textura de 1×1, e cada célula do patch é puxada para a cor média na hora em que é lida.

#include "gpu_dab_shaders.hpp"
#include "../../brush/smudge_mix.hpp"

namespace Draw::GpuDab {

// Cada nível soma blocos de kTipSumFactor × kTipSumFactor células do nível anterior.
inline constexpr int kTipSumFactor = 8;

// Um nível da soma. No primeiro (`masked`), só entram as células do patch dentro do círculo do
// carimbo; os seguintes só somam. Saídas como as do patch: faixas 0–3 e (faixas 4–5, quantidade).
inline constexpr const char* kTipSumFragment = R"(#version 330 core
uniform sampler2D source_lo;
uniform sampler2D source_hi;
uniform int factor;
uniform bool masked;
uniform vec2 origin_from_center;   // canto do patch menos o centro do carimbo, em pixels
uniform float step_px;
uniform float radius2;
layout(location = 0) out vec4 sum_lo;
layout(location = 1) out vec4 sum_hi;
void main() {
    ivec2 block = ivec2(gl_FragCoord.xy) * factor;
    ivec2 size = textureSize(source_lo, 0);
    vec4 lo = vec4(0);
    vec4 hi = vec4(0);
    for (int r = 0; r < factor; ++r) {
        for (int c = 0; c < factor; ++c) {
            ivec2 at = block + ivec2(c, r);
            if (at.x >= size.x || at.y >= size.y) continue;
            if (masked) {
                vec2 d = origin_from_center + (vec2(at) + 0.5) * step_px;
                if (dot(d, d) > radius2) continue;
            }
            lo += texelFetch(source_lo, at, 0);
            hi += texelFetch(source_hi, at, 0);
        }
    }
    sum_lo = lo;
    sum_hi = hi;
}
)";

// Para os programas que leem o patch: a célula lida vai `tip_pull` em direção à cor média da ponta
// e mantém a própria quantidade de tinta (c = a · cor). `hi` = (faixas 4–5, quantidade).
inline std::string TipMeanGlsl() {
    std::string glsl = R"(
uniform sampler2D tip_sum_lo;
uniform sampler2D tip_sum_hi;
uniform float tip_pull;
void PullToTipMean(inout vec4 lo, inout vec4 hi) {
    if (tip_pull <= 0) return;
    vec4 total_lo = texelFetch(tip_sum_lo, ivec2(0), 0);
    vec4 total_hi = texelFetch(tip_sum_hi, ivec2(0), 0);
    if (total_hi.z <= $MinTipInk) return;
    float share = hi.z / total_hi.z;
    lo += (total_lo * share - lo) * tip_pull;
    hi.xy += (total_hi.xy * share - hi.xy) * tip_pull;
}
)";
    Detail::ReplaceAll(glsl, "$MinTipInk", Detail::FloatGlsl(kMinTipInk));
    return glsl;
}

} // namespace Draw::GpuDab
