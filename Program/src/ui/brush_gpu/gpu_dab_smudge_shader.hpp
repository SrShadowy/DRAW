#pragma once

// Programas do dedo (Smudge): a absorção no patch e o depósito. O dedo simples (sRGB direto) e o
// dedo com patch de mistura têm programas próprios, sem a chave `plain_ink` num shader só.

#include "gpu_dab_shaders.hpp"
#include "gpu_dab_tip_mix_shaders.hpp"

namespace Draw::GpuDab {

// Absorção do patch de mistura: cada célula soma o bloco step×step da camada, pesado pelo alfa,
// no espaço de mistura, mistura com o que carregava e recebe a tinta própria. Saídas: faixas 0–3
// e (faixas 4–5, quantidade de tinta).
inline std::string AbsorbMixFragment() {
    std::string glsl = R"(#version 330 core
uniform sampler2D layer;
uniform sampler2D previous_lo;
uniform sampler2D previous_hi;
uniform ivec2 patch_origin;
uniform int step_px;
uniform float keep;
uniform float load_amount;
uniform float load_alpha;
uniform vec4 load_lo;
uniform vec2 load_hi;
layout(location = 0) out vec4 ink_lo;
layout(location = 1) out vec4 ink_hi;
)";
    glsl += MixSpaceGlsl();
    glsl += TipMeanGlsl();
    glsl += R"(
void main() {
    ivec2 cell = ivec2(gl_FragCoord.xy);
    ivec2 limit = textureSize(layer, 0) - 1;
    vec4 sum_lo = vec4(0);
    vec2 sum_hi = vec2(0);
    float sum_a = 0;
    for (int r = 0; r < step_px; ++r) {
        for (int c = 0; c < step_px; ++c) {
            vec4 under = texelFetch(layer, clamp(patch_origin + cell * step_px + ivec2(c, r), ivec2(0), limit), 0);
            if (under.a <= 0) continue;
            vec4 lo;
            vec2 hi;
            EncodeMix(under.rgb * $ChannelMax, lo, hi);
            sum_a += under.a;
            sum_lo += lo * under.a;
            sum_hi += hi * under.a;
        }
    }
    float fresh = (1 - keep) / float(step_px * step_px);
    // No primeiro carimbo do traço o patch ainda não carrega nada: a textura dele é memória sem
    // dono (pode ter NaN, e NaN × 0 não é zero), então nem é lida.
    vec4 old_lo = keep > 0 ? texelFetch(previous_lo, cell, 0) : vec4(0);
    vec4 old_hi = keep > 0 ? texelFetch(previous_hi, cell, 0) : vec4(0);
    // A mistura dentro da ponta do carimbo anterior entra aqui, na leitura do que o patch carregava.
    PullToTipMean(old_lo, old_hi);
    vec4 lo = old_lo * keep + sum_lo * fresh;
    vec2 hi = old_hi.xy * keep + sum_hi * fresh;
    float amount = old_hi.z * keep + sum_a * fresh;
    amount += (load_alpha - amount) * load_amount;
    lo += (load_lo * load_alpha - lo) * load_amount;
    hi += (load_hi * load_alpha - hi) * load_amount;
    ink_lo = lo;
    ink_hi = vec4(hi, amount, 0);
}
)";
    Detail::ReplaceAll(glsl, "$ChannelMax", Detail::FloatGlsl(kChannelMax));
    return glsl;
}

// Absorção do dedo simples: cor pré-multiplicada em sRGB, sem espaço de mistura, tinta própria ou
// mistura dentro da ponta. Saída na faixa 0–3; a faixa 1 fica transparente.
inline std::string AbsorbPlainFragment() {
    std::string glsl = R"(#version 330 core
uniform sampler2D layer;
uniform sampler2D previous_lo;
uniform ivec2 patch_origin;
uniform int step_px;
uniform float keep;
layout(location = 0) out vec4 ink_lo;
layout(location = 1) out vec4 ink_hi;
void main() {
    ivec2 cell = ivec2(gl_FragCoord.xy);
    ivec2 limit = textureSize(layer, 0) - 1;
    vec4 sum_lo = vec4(0);
    for (int r = 0; r < step_px; ++r) {
        for (int c = 0; c < step_px; ++c) {
            vec4 under = texelFetch(layer, clamp(patch_origin + cell * step_px + ivec2(c, r), ivec2(0), limit), 0);
            if (under.a <= 0) continue;
            sum_lo += vec4(under.rgb * under.a, under.a) * $ChannelMax;
        }
    }
    float fresh = (1 - keep) / float(step_px * step_px);
    vec4 old_lo = keep > 0 ? texelFetch(previous_lo, cell, 0) : vec4(0);
    ink_lo = old_lo * keep + sum_lo * fresh;
    ink_hi = vec4(0);
}
)";
    Detail::ReplaceAll(glsl, "$ChannelMax", Detail::FloatGlsl(kChannelMax));
    return glsl;
}

// Depósito do dedo com mistura: lê o patch (já puxado para a média da ponta quando couber),
// mistura com o destino no espaço de mistura e quantiza com o mesmo dither do motor.
inline std::string SmudgeMixDepositFragment() {
    std::string body = R"(
uniform sampler2D patch_lo;
uniform sampler2D patch_hi;
uniform ivec2 patch_origin;
uniform int patch_step;
uniform int patch_cells;

void main() {
    ivec2 p = ivec2(floor(pixel));
    RequireSelected(p);
    float falloff = DabFalloff(p, pixel);
    float rate = dab_alpha * falloff;
    if (rate <= $MinSignificantAlpha) discard;

    ivec2 cell = p - patch_origin;
    int side = patch_step * patch_cells;
    if (cell.x < 0 || cell.y < 0 || cell.x >= side || cell.y >= side) discard;
    vec4 ink_lo;
    vec4 ink_hi;
    if (patch_step == 1) {
        ink_lo = texelFetch(patch_lo, cell, 0);
        ink_hi = texelFetch(patch_hi, cell, 0);
    } else {
        vec2 uv = (pixel - vec2(patch_origin)) / float(side);
        ink_lo = texture(patch_lo, uv);
        ink_hi = texture(patch_hi, uv);
    }
    PullToTipMean(ink_lo, ink_hi);
    float ink_a = ink_hi.z;

    vec4 dst = texelFetch(destination, p - destination_origin, 0);
    float dither = DitherUnit(p);
    if (lock_alpha && (dst.a <= 0 || ink_a <= 0)) discard;
    if (ink_a <= 0) {
        if (dst.a <= 0) discard;
        float out_a = Quantize(dst.a * (1 - rate) * $ChannelMax, dither);
        color = out_a == 0 ? vec4(0) : vec4(dst.rgb, out_a / $ChannelMax);
        return;
    }
    float ink_weight = ink_a * rate;
    float dst_weight = lock_alpha ? 1 - ink_weight : dst.a * (1 - rate);
    float total = dst_weight + ink_weight;
    float out_a = lock_alpha ? floor(dst.a * $ChannelMax + $HalfUnit) : Quantize(total * $ChannelMax, dither);
    if (out_a == 0 || total <= 0) {
        color = vec4(0);
        return;
    }
    float ink_scale = (lock_alpha ? rate : ink_weight / max(ink_a, 1e-6)) / total;
    vec4 mixed_lo = ink_lo * ink_scale;
    vec2 mixed_hi = ink_hi.xy * ink_scale;
    if (dst_weight > 0) {
        vec4 under_lo;
        vec2 under_hi;
        EncodeMix(dst.rgb * $ChannelMax, under_lo, under_hi);
        mixed_lo += under_lo * (dst_weight / total);
        mixed_hi += under_hi * (dst_weight / total);
    }
    vec3 rgb = DecodeMix(mixed_lo, mixed_hi);
    color = vec4(Quantize(rgb.r, dither), Quantize(rgb.g, dither), Quantize(rgb.b, dither), out_a) / $ChannelMax;
}
)";
    Detail::ReplaceAll(body, "$MinSignificantAlpha", Detail::FloatGlsl(kMinSignificantAlpha));
    Detail::ReplaceAll(body, "$ChannelMax", Detail::FloatGlsl(kChannelMax));
    Detail::ReplaceAll(body, "$HalfUnit", Detail::FloatGlsl(kHalfUnit));
    return DepositCommonGlsl() + MixSpaceGlsl() + TipMeanGlsl() + body;
}

// Depósito do dedo simples (ApplySmudgePixel do motor): tinta pré-multiplicada em sRGB.
inline std::string SmudgePlainDepositFragment() {
    std::string body = R"(
uniform sampler2D patch_lo;
uniform ivec2 patch_origin;
uniform int patch_step;
uniform int patch_cells;

vec4 DepositPlainInk(vec4 ink, vec4 dst, float rate, float dither) {
    if (lock_alpha) {
        if (dst.a <= 0 || ink.a <= 0) discard;
        // Alfa travado: só a cor muda, pesada pela quantidade de tinta no patch.
        float t = rate * ink.a / $ChannelMax;
        vec3 rgb = dst.rgb + (ink.rgb * ($ChannelMax / ink.a) - dst.rgb) * t;
        return vec4(Quantize(rgb.r, dither), Quantize(rgb.g, dither), Quantize(rgb.b, dither), dst.a);
    }
    float da = dst.a / $ChannelMax;
    float new_a = dst.a + (ink.a - dst.a) * rate;
    vec3 new_rgb = dst.rgb * da + (ink.rgb - dst.rgb * da) * rate;
    float out_a = Quantize(new_a, dither);
    if (out_a == 0) return vec4(0);
    vec3 rgb = new_rgb * ($ChannelMax / new_a);
    return vec4(Quantize(rgb.r, dither), Quantize(rgb.g, dither), Quantize(rgb.b, dither), out_a);
}

void main() {
    ivec2 p = ivec2(floor(pixel));
    RequireSelected(p);
    float falloff = DabFalloff(p, pixel);
    float rate = dab_alpha * falloff;
    if (rate <= $MinSignificantAlpha) discard;

    ivec2 cell = p - patch_origin;
    int side = patch_step * patch_cells;
    if (cell.x < 0 || cell.y < 0 || cell.x >= side || cell.y >= side) discard;
    vec4 ink_lo;
    if (patch_step == 1) {
        ink_lo = texelFetch(patch_lo, cell, 0);
    } else {
        vec2 uv = (pixel - vec2(patch_origin)) / float(side);
        ink_lo = texture(patch_lo, uv);
    }
    vec4 dst = texelFetch(destination, p - destination_origin, 0);
    color = DepositPlainInk(ink_lo, floor(dst * $ChannelMax + $HalfUnit), rate, DitherUnit(p)) / $ChannelMax;
}
)";
    Detail::ReplaceAll(body, "$MinSignificantAlpha", Detail::FloatGlsl(kMinSignificantAlpha));
    Detail::ReplaceAll(body, "$ChannelMax", Detail::FloatGlsl(kChannelMax));
    Detail::ReplaceAll(body, "$HalfUnit", Detail::FloatGlsl(kHalfUnit));
    return DepositCommonGlsl() + body;
}

} // namespace Draw::GpuDab
