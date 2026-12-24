#pragma once

// Programa da camada residente quando a pilha não é só Normal: um ladrilho da folha como
// papel ⊕ (camadas de baixo, a camada riscada com o modo dela, cada passo de cima com o seu).
// É a conta de BlendMath (core/effects/blend_modes.hpp) pixel a pixel, em 0–255 e com o mesmo
// arredondamento a cada camada. As texturas são retas e lidas sem filtro: quem reduz para a janela
// reduz o ladrilho pronto (GpuComposedTile).

#include "gpu_dab_shaders.hpp"
#include "../../core/effects/blend_modes.hpp"
#include "../../render/layer_sandwich.hpp"

#include <string>

namespace Draw::GpuDab {

// Unidades de textura do programa: 0 a camada, 1 as de baixo, 2 a cobertura (máscara e recorte);
// a 3 é do ladrilho composto (gpu_composed_tile.cpp); os passos de cima vêm depois.
inline constexpr int kStackLayerUnit = 0;
inline constexpr int kStackBelowUnit = 1;
inline constexpr int kStackCoverUnit = 2;
inline constexpr int kStackFirstStepUnit = 4;
inline constexpr int kStackClipBaseUnit = kStackFirstStepUnit + static_cast<int>(kMaxSandwichSteps);

inline std::string ModeGlsl(BlendMode mode) { return std::to_string(static_cast<int>(mode)); }

inline std::string StackFragment() {
    std::string glsl = R"(#version 330 core
uniform sampler2D layer;
uniform sampler2D below;
uniform sampler2D cover;
uniform sampler2D clip_base;      // a base do recorte da camada: cor como se fosse opaca, alfa = cobertura
uniform bool in_clip_group;
uniform bool has_clip_base;
uniform bool has_below;
uniform bool has_cover;
uniform int layer_mode;
uniform float layer_opacity;
uniform bool has_layer_color;
uniform vec3 layer_color;      // 0–255
uniform vec3 sub_color;
uniform vec3 paper;            // 0–1
uniform vec3 outline;
uniform float outline_width;
$StepUniforms
in vec2 sheet_px;
in vec2 tile_uv;
out vec4 color;

vec4 Bytes(vec4 c) { return floor(c * 255 + 0.5); }
vec3 Round(vec3 c) { return floor(clamp(c + 0.5, 0, 255)); }
float Luma(vec3 c) { return dot(c, vec3($LumaRed, $LumaGreen, $LumaBlue)); }
// Divisão inteira de inteiros guardados em ponto flutuante: o meio evita cair um abaixo.
vec3 IntDiv(vec3 a, vec3 b) { return floor((a + 0.5) / b); }

// n * 255 / m, até 255; sem divisor, 0 se n for 0 e 255 se não.
vec3 Ratio(vec3 n, vec3 m) {
    vec3 divided = min(IntDiv(n * 255, max(m, vec3(1))), 255);
    return mix(divided, mix(vec3(255), vec3(0), equal(n, vec3(0))), equal(m, vec3(0)));
}

// O canal onde os dois cobrem, com a cobertura `sa` da origem fora da conta (CompositeWithAlpha).
vec3 BlendCovered(vec3 d, vec3 s, int mode) {
    vec3 byte = vec3(255);
    vec3 multiply2 = IntDiv(2 * d * s, byte);
    vec3 screen2 = 255 - IntDiv(2 * (255 - d) * (255 - s), byte);
    if (mode == $Multiply) return IntDiv(d * s, byte);
    if (mode == $Screen) return 255 - IntDiv((255 - d) * (255 - s), byte);
    if (mode == $Overlay) return mix(screen2, multiply2, lessThan(d, vec3(128)));
    if (mode == $HardLight) return mix(screen2, multiply2, lessThan(s, vec3(128)));
    if (mode == $Darken) return min(d, s);
    if (mode == $Lighten) return max(d, s);
    if (mode == $Difference) return abs(d - s);
    if (mode == $Exclusion) return IntDiv(d * (255 - s) + s * (255 - d), byte);
    if (mode == $PinLight) return max(2 * s - 255, min(d, 2 * s));
    if (mode == $HardMix) return mix(vec3(0), byte, greaterThan(d + s, byte));
    if (mode == $Subtract) return max(d - s, vec3(0));
    if (mode == $Divide) return Ratio(d, s);
    if (mode == $VividLight) {
        return mix(Ratio(d, 2 * (255 - s)), 255 - Ratio(255 - d, 2 * s), lessThan(s, vec3(128)));
    }
    if (mode == $ColorBurn) {
        vec3 burnt = clamp(255 - IntDiv((255 - d) * 255, max(s, vec3(1))), 0, 255);
        return mix(burnt, vec3(0), equal(s, vec3(0)));
    }
    // Luz suave
    vec3 df = d / 255;
    vec3 sf = s / 255;
    vec3 darker = df - (1 - 2 * sf) * df * (1 - df);
    vec3 lighter = df + (2 * sf - 1) * (sqrt(df) - df);
    return Round(mix(lighter, darker, lessThanEqual(sf, vec3(0.5))) * 255);
}

// Modos em que a cobertura entra antes do corte em 0..255 (CompositeFadeThenClamp).
bool FadesFirst(int mode) {
    return mode == $Luminosity || mode == $Shade || mode == $ColorDodge || mode == $LinearLight;
}
vec3 BlendFaded(vec3 d, vec3 s, float sa, int mode) {
    if (mode == $Luminosity) return min(d + sa * s, 255);
    if (mode == $Shade) return clamp(d + sa * (s - 255), 0, 255);
    if (mode == $LinearLight) return clamp(d + sa * (2 * s - 255), 0, 255);
    vec3 faded = s * sa;
    return mix(min(d * 255 / max(255 - faded, vec3(1e-6)), 255), vec3(255), greaterThanEqual(faded, vec3(255)));
}

// Matiz, Cor e os quatro de ColorSource trocam a cor da origem e misturam como o Normal.
float Saturation(vec3 c) { return max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b)); }
vec3 WithSatAndLuma(vec3 hue, float sat, float target) {
    float low_s = min(hue.r, min(hue.g, hue.b));
    float span = Saturation(hue);
    vec3 c = span > 0 ? (hue - low_s) * sat / span : vec3(0);
    c += target - Luma(c);
    float lum = Luma(c);
    float low = min(c.r, min(c.g, c.b));
    float high = max(c.r, max(c.g, c.b));
    if (low < 0) c = lum + (c - lum) * lum / (lum - low);
    if (high > 255) c = lum + (c - lum) * (255 - lum) / (high - lum);
    return c;
}
bool ReplacesColor(int mode) {
    return mode == $Saturation || mode == $Luminance || mode == $DarkerColor || mode == $LighterColor;
}
vec3 ColorSource(vec3 s, vec3 d, int mode) {
    if (mode == $Saturation) return WithSatAndLuma(d, Saturation(s), Luma(d));
    if (mode == $Luminance) return WithSatAndLuma(d, Saturation(d), Luma(s));
    if (mode == $DarkerColor) return Luma(s) < Luma(d) ? s : d;
    return Luma(s) > Luma(d) ? s : d;
}

// Dissolver: BlendMath::DissolveLevel do pixel no ladrilho.
float DissolveLevel() {
    ivec2 at = min(ivec2(tile_uv * $TileSize), ivec2($TileSize - 1));
    uint h = uint(at.y * $TileSize + at.x + 1) * $DissolveSeedu;
    h ^= h >> 15;
    h *= $DissolveMixu;
    h ^= h >> 13;
    return float(1u + h % 255u);
}

// `s` (0–255, reto) sobre `d`, com o modo e a opacidade: BlendMath::Blend.
vec4 Blend(vec4 d, vec4 s, int mode, float opacity) {
    if (mode == $Binary) {
        if (s.a < $BinaryMinAlpha) return d;
        s = Luma(s.rgb) < $BinaryThreshold ? vec4(0, 0, 0, 255) : vec4(255);
        mode = $Normal;
    }
    if (mode == $Dissolve) return s.a * opacity >= DissolveLevel() ? vec4(s.rgb, 255) : d;
    float sa = s.a / 255 * opacity;
    if (sa <= 0) return d;
    float da = d.a / 255;
    if (da <= 0) return vec4(s.rgb, floor(clamp(sa * 255 + 0.5, 0, 255)));
    if (mode == $Hue) { s.rgb = Round(WithSatAndLuma(s.rgb, Saturation(d.rgb), Luma(d.rgb))); mode = $Normal; }
    if (mode == $Color) { s.rgb = floor(clamp(s.rgb + Luma(d.rgb) - Luma(s.rgb), 0, 255)); mode = $Normal; }
    if (ReplacesColor(mode)) { s.rgb = Round(mix(s.rgb, ColorSource(s.rgb, d.rgb, mode), da)); mode = $Normal; }
    float out_a = sa + da * (1 - sa);
    vec3 both;
    if (mode == $Normal) both = sa * s.rgb + (1 - sa) * d.rgb;
    else if (FadesFirst(mode)) both = BlendFaded(d.rgb, s.rgb, sa, mode);
    else both = sa * BlendCovered(d.rgb, s.rgb, mode) + (1 - sa) * d.rgb;
    vec3 c = (sa * (1 - da) * s.rgb + da * both) / out_a;
    return vec4(Round(c), floor(clamp(out_a * 255 + 0.5, 0, 255)));
}

float OutlineCoverage() {
    vec2 to_edge = min(sheet_px, vec2(textureSize(layer, 0)) - sheet_px);
    float inside = min(to_edge.x, to_edge.y);
    float pixel = length(vec2(dFdx(sheet_px.x), dFdy(sheet_px.x)));
    float reach = outline_width / 2;
    return clamp((min(reach, inside + pixel / 2) - max(-reach, inside - pixel / 2)) / pixel, 0, 1);
}

void main() {
    ivec2 in_tile = min(ivec2(tile_uv * $TileSize), ivec2($TileSize - 1));
    ivec2 on_sheet = clamp(ivec2(floor(sheet_px)), ivec2(0), textureSize(layer, 0) - 1);
    vec4 sum = has_below ? Bytes(texelFetch(below, in_tile, 0)) : vec4(0);
    vec4 painted = Bytes(texelFetch(layer, on_sheet, 0));
    if (has_layer_color) {
        float y = floor((dot(painted.rgb, vec3(299, 587, 114)) + 0.5) / 1000);
        painted.rgb = IntDiv(layer_color * (255 - y) + sub_color * y + 127, vec3(255));
    }
    if (has_cover) painted.a = floor((painted.a * Bytes(texelFetch(cover, in_tile, 0)).r + 0.5) / 255);
    // Conjunto de recorte (renderer_clip.cpp): as recortadas pintam em `group`, a base como se fosse
    // opaca, e o conjunto entra sobre `behind` com a cobertura da base, `coverage`.
    vec4 behind = sum;
    vec4 group;
    float coverage;
    bool group_open = in_clip_group;
    if (in_clip_group) {
        vec4 base = has_clip_base ? Bytes(texelFetch(clip_base, in_tile, 0)) : vec4(0);
        group = Blend(vec4(base.rgb, 255), painted, layer_mode, layer_opacity);
        coverage = base.a;
    } else {
        vec4 base = Blend(vec4(0), painted, layer_mode, layer_opacity);
        group = Blend(sum, vec4(base.rgb, 255), layer_mode, 1);
        coverage = base.a;
        sum = Blend(sum, painted, layer_mode, layer_opacity);
    }
$StepBlends
    if (group_open && coverage > 0) sum = Blend(behind, vec4(group.rgb, coverage), $Normal, 1);
    vec3 c = outline_width > 0 ? mix(paper, outline, OutlineCoverage()) : paper;
    color = vec4(mix(c, sum.rgb / 255, sum.a / 255), 1);
}
)";
    // GLSL 3.30 não aceita índice variável em vetor de texturas: um trecho por passo.
    std::string uniforms;
    std::string blends;
    for (size_t i = 0; i < kMaxSandwichSteps; ++i) {
        const std::string n = std::to_string(i);
        uniforms += "uniform sampler2D step" + n + ";\nuniform bool has_step" + n + ";\nuniform int step_mode" + n +
                    ";\nuniform bool step_clipped" + n + ";\n";
        blends += "    if (has_step" + n + ") {\n        vec4 s = Bytes(texelFetch(step" + n +
                  ", in_tile, 0));\n        if (step_clipped" + n + ") {\n            group = Blend(group, s, step_mode" + n +
                  ", 1);\n            group_open = true;\n        } else {\n            if (group_open && coverage > 0) "
                  "sum = Blend(behind, vec4(group.rgb, coverage), $Normal, 1);\n            group_open = false;\n"
                  "            sum = Blend(sum, s, step_mode" + n + ", 1);\n        }\n    }\n";
    }
    Detail::ReplaceAll(glsl, "$StepUniforms", uniforms);
    Detail::ReplaceAll(glsl, "$StepBlends", blends);
    Detail::ReplaceAll(glsl, "$TileSize", std::to_string(Tile::SIZE));
    Detail::ReplaceAll(glsl, "$LumaRed", Detail::FloatGlsl(BlendMath::kLumaRed));
    Detail::ReplaceAll(glsl, "$LumaGreen", Detail::FloatGlsl(BlendMath::kLumaGreen));
    Detail::ReplaceAll(glsl, "$LumaBlue", Detail::FloatGlsl(BlendMath::kLumaBlue));
    Detail::ReplaceAll(glsl, "$BinaryMinAlpha", std::to_string(BlendMath::kBinaryMinAlpha));
    Detail::ReplaceAll(glsl, "$BinaryThreshold", Detail::FloatGlsl(BlendMath::kBinaryLumaThreshold));
    Detail::ReplaceAll(glsl, "$DissolveSeed", std::to_string(BlendMath::kDissolveSeed));
    Detail::ReplaceAll(glsl, "$DissolveMix", std::to_string(BlendMath::kDissolveMix));
    // Nomes que começam por outro nome vêm antes dele ($ColorDodge antes de $Color).
    const std::pair<const char*, BlendMode> modes[] = {
        {"$Multiply", BlendMode::Multiply},     {"$Screen", BlendMode::Screen},
        {"$Overlay", BlendMode::Overlay},       {"$Luminosity", BlendMode::Luminosity},
        {"$Shade", BlendMode::Shade},           {"$Binary", BlendMode::BinaryThreshold},
        {"$Darken", BlendMode::Darken},         {"$Lighten", BlendMode::Lighten},
        {"$ColorDodge", BlendMode::ColorDodge}, {"$ColorBurn", BlendMode::ColorBurn},
        {"$Color", BlendMode::Color},           {"$HardLight", BlendMode::HardLight},
        {"$Difference", BlendMode::Difference}, {"$LinearLight", BlendMode::LinearLight},
        {"$Hue", BlendMode::Hue},               {"$Normal", BlendMode::Normal},
        {"$Saturation", BlendMode::Saturation}, {"$Luminance", BlendMode::Luminance},
        {"$DarkerColor", BlendMode::DarkerColor}, {"$LighterColor", BlendMode::LighterColor},
        {"$Exclusion", BlendMode::Exclusion},   {"$VividLight", BlendMode::VividLight},
        {"$PinLight", BlendMode::PinLight},     {"$HardMix", BlendMode::HardMix},
        {"$Subtract", BlendMode::Subtract},     {"$Divide", BlendMode::Divide},
        {"$Dissolve", BlendMode::Dissolve},
    };
    for (const auto& [name, mode] : modes) {
        Detail::ReplaceAll(glsl, name, ModeGlsl(mode));
    }
    return glsl;
}

} // namespace Draw::GpuDab
