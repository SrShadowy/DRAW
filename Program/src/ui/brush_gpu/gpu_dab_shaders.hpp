#pragma once

// Programas do carimbo pela placa de vídeo (F64d): a mesma conta do dedo com patch de mistura do
// motor (brush/smudge_mix.cpp, brush/smudge_mix_stamp.cpp, brush/color_mix.cpp), em GLSL 3.30.
// As constantes da curva sRGB, do dither, da quantização e das faixas vêm de brush/color_math.hpp
// e brush/color_mix.hpp: não há número copiado à mão no shader. Diferenças conhecidas para o
// processador: ponto flutuante de 32 bits em toda a conta e funções exatas (pow, log, exp) no
// lugar das tabelas interpoladas.

#include "../../brush/color_math.hpp"
#include "../../brush/color_mix.hpp"
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace Draw::GpuDab {

namespace Detail {

inline std::string FloatGlsl(float value) { return std::format("{}", value); }
inline std::string FloatGlsl(double value) { return std::format("{}", value); }
inline std::string HexGlsl(uint32_t value) { return std::format("{:#x}u", value); }

inline void ReplaceAll(std::string& text, std::string_view token, std::string_view value) {
    for (size_t at = text.find(token); at != std::string::npos; at = text.find(token, at + value.size())) {
        text.replace(at, token.size(), value);
    }
}

} // namespace Detail

// Quadrado [0,1]² levado ao retângulo `box` (x0, y0, x1, y1) do alvo de tamanho `target`.
inline constexpr const char* kBoxVertexShader = R"(#version 330 core
layout(location = 0) in vec2 corner;
uniform vec4 box;
uniform vec2 target;
out vec2 pixel;
void main() {
    pixel = mix(box.xy, box.zw, corner);
    gl_Position = vec4(pixel / target * 2 - 1, 0, 1);
}
)";

// Espaço de mistura: codificar uma cor sRGB [0, 255] e voltar. Seis faixas em (vec4, vec2).
inline std::string MixSpaceGlsl() {
    std::string glsl = R"(
uniform int mix_mode;               // 0 regular, 1 perceptual, 2 pigmento
uniform vec3 band_weights[$MixBands];
uniform vec3 bands_to_rgb[$MixBands];
uniform float reflectance_floor;
uniform mat3 rgb_to_lms;
uniform mat3 lms_to_rgb;

vec3 SrgbToLinear(vec3 c) {
    return mix(c / $SrgbSlope, pow((c + $SrgbOffset) / $SrgbOffsetPlusOne, vec3($SrgbGamma)),
               step(vec3($SrgbKnee), c));
}

vec3 LinearToSrgbByte(vec3 linear) {
    vec3 c = clamp(linear, 0, 1);
    return $ChannelMax * mix(c * $SrgbSlope,
                              $SrgbOffsetPlusOne * pow(c, vec3($SrgbInvGamma)) - $SrgbOffset,
                              step(vec3($LinearKnee), c));
}

void EncodeMix(vec3 rgb_byte, out vec4 lo, out vec2 hi) {
    lo = vec4(rgb_byte, 0);
    hi = vec2(0);
    if (mix_mode == 0) return;
    vec3 linear = SrgbToLinear(rgb_byte / $ChannelMax);
    if (mix_mode == 1) {
        lo = vec4(pow(max(rgb_to_lms * linear, vec3(0)), vec3(1.0 / 3.0)), 0);
        return;
    }
    float band[$MixBands];
    for (int i = 0; i < $MixBands; ++i) {
        float reflectance = clamp(dot(band_weights[i], linear), 0, 1);
        band[i] = log(reflectance_floor + (1 - reflectance_floor) * reflectance);
    }
    lo = vec4(band[0], band[1], band[2], band[3]);
    hi = vec2(band[4], band[5]);
}

vec3 DecodeMix(vec4 lo, vec2 hi) {
    if (mix_mode == 0) return lo.rgb;
    if (mix_mode == 1) return LinearToSrgbByte(lms_to_rgb * (lo.rgb * lo.rgb * lo.rgb));
    float band[$MixBands] = float[$MixBands](lo.x, lo.y, lo.z, lo.w, hi.x, hi.y);
    vec3 linear = vec3(0);
    for (int i = 0; i < $MixBands; ++i) {
        float value = clamp(band[i], log(reflectance_floor), 0);
        linear += bands_to_rgb[i] * ((exp(value) - reflectance_floor) / (1 - reflectance_floor));
    }
    return LinearToSrgbByte(linear);
}
)";
    Detail::ReplaceAll(glsl, "$MixBands", std::format("{}", kMixBands));
    Detail::ReplaceAll(glsl, "$SrgbKnee", Detail::FloatGlsl(kSrgbKnee));
    Detail::ReplaceAll(glsl, "$LinearKnee", Detail::FloatGlsl(kLinearKnee));
    Detail::ReplaceAll(glsl, "$SrgbSlope", Detail::FloatGlsl(kSrgbSlope));
    Detail::ReplaceAll(glsl, "$SrgbOffsetPlusOne", Detail::FloatGlsl(1.0f + kSrgbOffset));
    Detail::ReplaceAll(glsl, "$SrgbOffset", Detail::FloatGlsl(kSrgbOffset));
    Detail::ReplaceAll(glsl, "$SrgbGamma", Detail::FloatGlsl(kSrgbGamma));
    Detail::ReplaceAll(glsl, "$SrgbInvGamma", Detail::FloatGlsl(1.0f / kSrgbGamma));
    Detail::ReplaceAll(glsl, "$ChannelMax", Detail::FloatGlsl(kChannelMax));
    return glsl;
}

// Absorção do patch: cada célula soma o bloco step×step da camada (borda repetida fora da folha),
// pesado pelo alfa, mistura com o que carregava e recebe a tinta própria. Saídas: faixas 0–3 e
// (faixas 4–5, quantidade de tinta).
inline constexpr const char* kAbsorbFragmentHead = R"(#version 330 core
uniform sampler2D layer;
uniform sampler2D previous_lo;
uniform sampler2D previous_hi;
uniform ivec2 patch_origin;
uniform int step_px;
uniform float keep;
uniform bool plain_ink;             // dedo sem mistura: cor pré-multiplicada em sRGB, 0–255
uniform float load_amount;
uniform float load_alpha;
uniform vec4 load_lo;
uniform vec2 load_hi;
layout(location = 0) out vec4 ink_lo;
layout(location = 1) out vec4 ink_hi;
)";

inline std::string AbsorbFragmentMain() {
    std::string glsl = R"(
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
            if (plain_ink) {
                sum_lo += vec4(under.rgb * under.a, under.a) * $ChannelMax;
                continue;
            }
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
    if (plain_ink) {
        ink_lo = old_lo * keep + sum_lo * fresh;
        ink_hi = vec4(0);
        return;
    }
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

// Depósito: borda (redonda ou ponta customizada girada), textura, taxa, mistura com o destino no
// espaço de mistura e quantização com o mesmo dither do motor (posição do pixel + índice do carimbo).
inline constexpr const char* kDepositFragmentHead = R"(#version 330 core
uniform sampler2D destination;      // cópia da caixa do carimbo, antes de pintar
uniform ivec2 destination_origin;
uniform sampler2D patch_lo;
uniform sampler2D patch_hi;
uniform ivec2 patch_origin;
uniform int patch_step;
uniform int patch_cells;
uniform vec2 center;
uniform float r_outer;
uniform float r_inner2;
uniform float fade;
uniform float dab_alpha;
uniform bool custom_tip;
uniform sampler2D tip;
uniform vec4 tip_frame;             // cos, sen, 1/raio, 1/arredondamento
uniform bool has_texture;
uniform sampler2D grain;
uniform ivec2 grain_offset;
uniform bool grain_subtract;
uniform float grain_strength;
uniform uint dab_index;
uniform bool plain_ink;             // dedo sem mistura (ApplySmudgePixel do motor)
uniform bool blur_mode;             // Desfoque: não usa o patch, lê os vizinhos do destino
uniform int paint_mode;             // 0 = não; 1 Cor/Pincel/Aquarela, 2 Marcador
uniform vec3 ink_rgb;               // a tinta do carimbo em 0–255, e a mesma no espaço de mistura
uniform vec4 ink_lo;
uniform vec2 ink_hi;
uniform float marker_max_alpha;
uniform ivec2 sheet_size;
uniform bool lock_alpha;            // transparência travada: o alfa do destino não muda
uniform int selection_shape;        // 0 sem seleção, 1 só a caixa, 2 caixa e máscara
uniform ivec4 selection_bounds;     // x0, y0, x1, y1 (x1/y1 exclusivos)
uniform sampler2D selection_mask;
in vec2 pixel;
out vec4 color;
)";

inline std::string DepositFragmentMain() {
    std::string glsl = R"(
float TipAt(vec2 d) {
    vec2 turned = vec2(d.x * tip_frame.x - d.y * tip_frame.y, d.x * tip_frame.y + d.y * tip_frame.x);
    vec2 uv = vec2(turned.x * tip_frame.z, turned.y * tip_frame.z * tip_frame.w);
    if (abs(uv.x) > 1 || abs(uv.y) > 1) return 0.0;
    ivec2 last = textureSize(tip, 0) - 1;
    vec2 at = (uv * 0.5 + 0.5) * vec2(last);
    ivec2 i0 = ivec2(at);
    ivec2 i1 = min(i0 + 1, last);
    vec2 w = at - vec2(i0);
    float top = mix(texelFetch(tip, i0, 0).r, texelFetch(tip, ivec2(i1.x, i0.y), 0).r, w.x);
    float bottom = mix(texelFetch(tip, ivec2(i0.x, i1.y), 0).r, texelFetch(tip, i1, 0).r, w.x);
    return mix(top, bottom, w.y);
}

float DitherUnit(ivec2 p) {
    uint h = (uint(p.x) * $DitherXStride) ^ ((uint(p.y) * $DitherYStride) ^ (dab_index * $DitherDabStride));
    h ^= h >> 16;
    h *= $DitherMixA;
    h ^= h >> 15;
    h *= $DitherMixB;
    h ^= h >> 16;
    return (float(h & $DitherLowMask16) + $HalfUnit) * $DitherUnitScale;
}

// Valor inteiro passa direto; o resto trunca valor + dither (o mesmo do QuantizeChannel do motor).
float Quantize(float value, float dither) {
    float c = clamp(value, 0, $ChannelMax);
    float nearest = floor(c + $HalfUnit);
    return abs(c - nearest) < $QuantizeExactEpsilon ? nearest : min(floor(c + dither), $ChannelMax);
}

vec4 BlurPixel(ivec2 p, float falloff, float dither);   // gpu_dab_blur_shader.hpp
vec4 PaintPixel(ivec2 p, float falloff, float dither);  // gpu_dab_paint_shader.hpp

// Dedo sem mistura: `ink` é a cor pré-multiplicada do patch e `dst` o destino, os dois em 0–255.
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
    if (selection_shape != 0) {
        if (p.x < selection_bounds.x || p.y < selection_bounds.y || p.x >= selection_bounds.z ||
            p.y >= selection_bounds.w) discard;
        if (selection_shape == 2 && texelFetch(selection_mask, p, 0).r <= 0) discard;
    }
    vec2 d = pixel - center;
    float falloff;
    if (custom_tip) {
        falloff = TipAt(d);
        if (falloff <= $MinCustomTipFalloff) discard;
    } else {
        float dist2 = dot(d, d);
        if (dist2 > r_outer * r_outer) discard;
        falloff = dist2 <= r_inner2 ? 1.0 : clamp((r_outer - sqrt(dist2)) / fade, 0, 1);
    }
    if (has_texture) {
        ivec2 size = textureSize(grain, 0);
        ivec2 at = ((p + grain_offset) % size + size) % size;
        float m = texelFetch(grain, at, 0).r;
        falloff = grain_subtract ? max(0, falloff - (m + 1 - grain_strength)) : falloff * m * grain_strength;
        if (falloff <= 0) discard;
    }
    if (blur_mode) {
        color = BlurPixel(p, falloff, DitherUnit(p)) / $ChannelMax;
        return;
    }
    if (paint_mode != 0) {
        color = PaintPixel(p, falloff, DitherUnit(p)) / $ChannelMax;
        return;
    }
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
    if (plain_ink) {
        color = DepositPlainInk(ink_lo, floor(dst * $ChannelMax + $HalfUnit), rate, dither) / $ChannelMax;
        return;
    }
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
    Detail::ReplaceAll(glsl, "$DitherXStride", Detail::HexGlsl(kDitherXStride));
    Detail::ReplaceAll(glsl, "$DitherYStride", Detail::HexGlsl(kDitherYStride));
    Detail::ReplaceAll(glsl, "$DitherDabStride", Detail::HexGlsl(kDitherDabStride));
    Detail::ReplaceAll(glsl, "$DitherMixA", Detail::HexGlsl(kDitherMixA));
    Detail::ReplaceAll(glsl, "$DitherMixB", Detail::HexGlsl(kDitherMixB));
    Detail::ReplaceAll(glsl, "$DitherLowMask16", Detail::HexGlsl(kDitherLowMask16));
    Detail::ReplaceAll(glsl, "$HalfUnit", Detail::FloatGlsl(kHalfUnit));
    Detail::ReplaceAll(glsl, "$DitherUnitScale", Detail::FloatGlsl(kDitherUnitScale));
    Detail::ReplaceAll(glsl, "$QuantizeExactEpsilon", Detail::FloatGlsl(kQuantizeExactEpsilon));
    Detail::ReplaceAll(glsl, "$ChannelMax", Detail::FloatGlsl(kChannelMax));
    Detail::ReplaceAll(glsl, "$MinCustomTipFalloff", Detail::FloatGlsl(kMinCustomTipFalloff));
    Detail::ReplaceAll(glsl, "$MinSignificantAlpha", Detail::FloatGlsl(kMinSignificantAlpha));
    return glsl;
}

// A absorção cobre o alvo inteiro (o patch).
inline constexpr const char* kFullVertexShader = R"(#version 330 core
layout(location = 0) in vec2 corner;
void main() { gl_Position = vec4(corner * 2 - 1, 0, 1); }
)";

} // namespace Draw::GpuDab
