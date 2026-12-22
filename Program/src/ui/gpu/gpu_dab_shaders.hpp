#pragma once

// Trecho comum dos programas do carimbo pela placa de vídeo (F64d): constantes do motor, espaço
// de mistura, dither, quantização, ponta, textura e seleção. Cada família de carimbo tem o seu
// próprio arquivo/programa (gpu_dab_smudge_shader.hpp, gpu_dab_blur_shader.hpp,
// gpu_dab_paint_shader.hpp): uma ferramenta nova entra como arquivo novo, sem mexer nas outras.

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

// A absorção cobre o alvo inteiro (o patch).
inline constexpr const char* kFullVertexShader = R"(#version 330 core
layout(location = 0) in vec2 corner;
void main() { gl_Position = vec4(corner * 2 - 1, 0, 1); }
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

// Cabeçalho e funções comuns a todo programa de depósito: destino, seleção, ponta, textura,
// dither e quantização. As famílias só acrescentam o seu `main` e os uniformes/texturas próprios.
inline std::string DepositCommonGlsl() {
    std::string glsl = R"(#version 330 core
uniform sampler2D destination;      // cópia da caixa do carimbo, antes de pintar
uniform ivec2 destination_origin;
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
uniform bool lock_alpha;            // transparência travada: o alfa do destino não muda
uniform int selection_shape;        // 0 sem seleção, 1 só a caixa, 2 caixa e máscara
uniform ivec4 selection_bounds;     // x0, y0, x1, y1 (x1/y1 exclusivos)
uniform sampler2D selection_mask;
in vec2 pixel;
out vec4 color;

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

void RequireSelected(ivec2 p) {
    if (selection_shape != 0) {
        if (p.x < selection_bounds.x || p.y < selection_bounds.y || p.x >= selection_bounds.z ||
            p.y >= selection_bounds.w) discard;
        if (selection_shape == 2 && texelFetch(selection_mask, p, 0).r <= 0) discard;
    }
}

// Cobertura da ponta (redonda ou customizada girada) com a textura de padrão, se houver.
float DabFalloff(ivec2 p, vec2 pixel) {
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
    return falloff;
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
    return glsl;
}

} // namespace Draw::GpuDab
