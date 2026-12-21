#pragma once

// Programa da camada residente: um ladrilho da folha desenhado na janela como
// papel ⊕ camadas de baixo ⊕ camada riscada ⊕ camadas de cima.

namespace Draw::GpuDab {

// O quadrado [0,1]² vira o ladrilho (origem + extensão, em pixels da folha) e passa pela vista.
inline constexpr const char* kTileVertexShader = R"(#version 330 core
layout(location = 0) in vec2 corner;
uniform mat4 transform;
uniform vec2 origin;
uniform vec2 extent;
uniform float tile_size;
out vec2 sheet_px;
out vec2 tile_uv;
void main() {
    sheet_px = origin + corner * extent;
    tile_uv = corner * extent / tile_size;
    gl_Position = transform * vec4(sheet_px, 0, 1);
}
)";

// `below` e `above` chegam pré-multiplicados (o filtro da placa mistura certo); a camada riscada é
// reta, então o filtro dela é feito aqui, pré-multiplicando cada vizinho antes de misturar.
inline constexpr const char* kTileFragmentShader = R"(#version 330 core
uniform sampler2D layer;
uniform sampler2D below;
uniform sampler2D above;
uniform bool has_below;
uniform bool has_above;
uniform bool smooth_filter;
uniform float layer_opacity;
uniform vec3 paper;
in vec2 sheet_px;
in vec2 tile_uv;
out vec4 color;

vec4 LayerAt(ivec2 p) {
    ivec2 limit = textureSize(layer, 0) - 1;
    vec4 c = texelFetch(layer, clamp(p, ivec2(0), limit), 0);
    return vec4(c.rgb * c.a, c.a);
}

vec4 LayerPremultiplied() {
    if (!smooth_filter) return LayerAt(ivec2(floor(sheet_px)));
    vec2 at = sheet_px - 0.5;
    ivec2 i0 = ivec2(floor(at));
    vec2 w = at - vec2(i0);
    vec4 top = mix(LayerAt(i0), LayerAt(i0 + ivec2(1, 0)), w.x);
    vec4 bottom = mix(LayerAt(i0 + ivec2(0, 1)), LayerAt(i0 + ivec2(1, 1)), w.x);
    return mix(top, bottom, w.y);
}

void main() {
    vec3 c = paper;
    if (has_below) {
        vec4 b = texture(below, tile_uv);
        c = b.rgb + c * (1 - b.a);
    }
    vec4 l = LayerPremultiplied() * layer_opacity;
    c = l.rgb + c * (1 - l.a);
    if (has_above) {
        vec4 a = texture(above, tile_uv);
        c = a.rgb + c * (1 - a.a);
    }
    color = vec4(c, 1);
}
)";

} // namespace Draw::GpuDab
