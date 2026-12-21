#pragma once

// Programas do carimbo pela placa de vídeo (F64d): a mesma conta do dedo com patch de mistura do
// motor (brush/smudge_mix.cpp, brush/smudge_mix_stamp.cpp, brush/color_mix.cpp), em GLSL 3.30.
// Diferenças conhecidas para o processador: ponto flutuante de 32 bits em toda a conta e funções
// exatas (pow, log, exp) no lugar das tabelas interpoladas.

namespace Draw::GpuDab {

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
inline constexpr const char* kMixSpaceGlsl = R"(
uniform int mix_mode;               // 0 regular, 1 perceptual, 2 pigmento
uniform vec3 band_weights[6];
uniform vec3 bands_to_rgb[6];
uniform float reflectance_floor;
uniform mat3 rgb_to_lms;
uniform mat3 lms_to_rgb;

vec3 SrgbToLinear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

vec3 LinearToSrgbByte(vec3 linear) {
    vec3 c = clamp(linear, 0, 1);
    return 255 * mix(c * 12.92, 1.055 * pow(c, vec3(1 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

void EncodeMix(vec3 rgb_byte, out vec4 lo, out vec2 hi) {
    lo = vec4(rgb_byte, 0);
    hi = vec2(0);
    if (mix_mode == 0) return;
    vec3 linear = SrgbToLinear(rgb_byte / 255);
    if (mix_mode == 1) {
        lo = vec4(pow(max(rgb_to_lms * linear, vec3(0)), vec3(1.0 / 3.0)), 0);
        return;
    }
    float band[6];
    for (int i = 0; i < 6; ++i) {
        float reflectance = clamp(dot(band_weights[i], linear), 0, 1);
        band[i] = log(reflectance_floor + (1 - reflectance_floor) * reflectance);
    }
    lo = vec4(band[0], band[1], band[2], band[3]);
    hi = vec2(band[4], band[5]);
}

vec3 DecodeMix(vec4 lo, vec2 hi) {
    if (mix_mode == 0) return lo.rgb;
    if (mix_mode == 1) return LinearToSrgbByte(lms_to_rgb * (lo.rgb * lo.rgb * lo.rgb));
    float band[6] = float[6](lo.x, lo.y, lo.z, lo.w, hi.x, hi.y);
    vec3 linear = vec3(0);
    for (int i = 0; i < 6; ++i) {
        float value = clamp(band[i], log(reflectance_floor), 0);
        linear += bands_to_rgb[i] * ((exp(value) - reflectance_floor) / (1 - reflectance_floor));
    }
    return LinearToSrgbByte(linear);
}
)";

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
uniform float load_amount;
uniform float load_alpha;
uniform vec4 load_lo;
uniform vec2 load_hi;
layout(location = 0) out vec4 ink_lo;
layout(location = 1) out vec4 ink_hi;
)";

inline constexpr const char* kAbsorbFragmentMain = R"(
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
            EncodeMix(under.rgb * 255, lo, hi);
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
in vec2 pixel;
out vec4 color;
)";

inline constexpr const char* kDepositFragmentMain = R"(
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
    uint h = (uint(p.x) * 0x1f1f1f1fu) ^ ((uint(p.y) * 0x9e3779b9u) ^ (dab_index * 0x85ebca6bu));
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return (float(h & 0xFFFFu) + 0.5) / 65536.0;
}

// Valor inteiro passa direto; o resto trunca valor + dither (o mesmo do QuantizeChannel do motor).
float Quantize(float value, float dither) {
    float c = clamp(value, 0, 255);
    float nearest = floor(c + 0.5);
    return abs(c - nearest) < 1e-4 ? nearest : min(floor(c + dither), 255);
}

void main() {
    ivec2 p = ivec2(floor(pixel));
    vec2 d = pixel - center;
    float falloff;
    if (custom_tip) {
        falloff = TipAt(d);
        if (falloff <= 0.001) discard;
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
    float rate = dab_alpha * falloff;
    if (rate <= 0.001) discard;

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
    float ink_a = ink_hi.z;

    vec4 dst = texelFetch(destination, p - destination_origin, 0);
    float dither = DitherUnit(p);
    if (ink_a <= 0) {
        if (dst.a <= 0) discard;
        float out_a = Quantize(dst.a * (1 - rate) * 255, dither);
        color = out_a == 0 ? vec4(0) : vec4(dst.rgb, out_a / 255);
        return;
    }
    float ink_weight = ink_a * rate;
    float dst_weight = dst.a * (1 - rate);
    float total = dst_weight + ink_weight;
    float out_a = Quantize(total * 255, dither);
    if (out_a == 0 || total <= 0) {
        color = vec4(0);
        return;
    }
    float ink_scale = (ink_weight / max(ink_a, 1e-6)) / total;
    vec4 mixed_lo = ink_lo * ink_scale;
    vec2 mixed_hi = ink_hi.xy * ink_scale;
    if (dst_weight > 0) {
        vec4 under_lo;
        vec2 under_hi;
        EncodeMix(dst.rgb * 255, under_lo, under_hi);
        mixed_lo += under_lo * (dst_weight / total);
        mixed_hi += under_hi * (dst_weight / total);
    }
    vec3 rgb = DecodeMix(mixed_lo, mixed_hi);
    color = vec4(Quantize(rgb.r, dither), Quantize(rgb.g, dither), Quantize(rgb.b, dither), out_a) / 255;
}
)";

// A absorção cobre o alvo inteiro (o patch).
inline constexpr const char* kFullVertexShader = R"(#version 330 core
layout(location = 0) in vec2 corner;
void main() { gl_Position = vec4(corner * 2 - 1, 0, 1); }
)";

} // namespace Draw::GpuDab
