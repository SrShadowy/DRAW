#include "group_outline.hpp"
#include "../core/canvas.hpp"
#include "../core/layer_tree.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

// Contorno de grupo: a silhueta é a união de tudo que a pasta desenhou. A distância de cada pixel
// até ela é a euclidiana EXATA (transformada de Felzenszwalb, separável, O(n)), então a borda sai
// redonda em qualquer direção, sem os degraus em octógono de uma varredura chamfer. A cobertura vem
// de BorderEffect::AlphaAt (a MESMA conta da borda do pincel), com a saída antisserrilhada em um
// pixel e a borda passando POR BAIXO das bordas semitransparentes do traço (sem fresta clara).

namespace Draw {

namespace {

// Pixel conta como dentro da silhueta a partir de meia cobertura: o contorno segue o meio da
// borda antisserrilhada do traço, não a franja quase transparente dela.
inline constexpr uint8_t kSilhouetteMinAlpha = 128;
inline constexpr uint8_t kOpaqueAlpha = 255;
inline constexpr double kChannelMax = 255;
inline constexpr double kHalfPixelPx = double{1} / 2;   // centro do pixel até a borda dele
inline constexpr double kEdgeRampPx = 1;                // largura do antisserrilhado da saída
inline constexpr double kAlphaProbeInsetPx = double{1} / 1024;
inline constexpr float kFarSq = std::numeric_limits<float>::max() / 4;
inline constexpr int32_t kOutlineReachSlackPx = 2;   // rampa de saída + arredondamento

// Distância ao quadrado até o ponto da linha mais perto entre os que têm `f` finito
// (envelope inferior de parábolas). `v`/`z` são áreas de trabalho do tamanho de `f` (+1 em z).
void DistanceTransform1D(const float* f, float* out, size_t n, std::vector<size_t>& v, std::vector<float>& z) {
    size_t k = 0;
    v[0] = 0;
    z[0] = -std::numeric_limits<float>::infinity();
    z[1] = std::numeric_limits<float>::infinity();
    for (size_t q = 1; q < n; ++q) {
        float s = 0;
        while (true) {
            const size_t p = v[k];
            s = ((f[q] + static_cast<float>(q * q)) - (f[p] + static_cast<float>(p * p))) /
                (2 * static_cast<float>(q) - 2 * static_cast<float>(p));
            if (s > z[k] || k == 0) {
                break;
            }
            --k;
        }
        if (s <= z[k]) {
            v[k] = q;   // k == 0: q substitui a primeira parábola
            z[k + 1] = std::numeric_limits<float>::infinity();
            continue;
        }
        ++k;
        v[k] = q;
        z[k] = s;
        z[k + 1] = std::numeric_limits<float>::infinity();
    }
    k = 0;
    for (size_t q = 0; q < n; ++q) {
        while (z[k + 1] < static_cast<float>(q)) {
            ++k;
        }
        const float d = static_cast<float>(q) - static_cast<float>(v[k]);
        out[q] = std::min(kFarSq, d * d + f[v[k]]);
    }
}

// Distância euclidiana ao quadrado de cada pixel até o pixel de silhueta mais próximo.
std::vector<float> SquaredDistanceToSilhouette(const Color32* region, size_t w, size_t h) {
    std::vector<float> dist(w * h, kFarSq);
    for (size_t i = 0; i < w * h; ++i) {
        if (region[i].a >= kSilhouetteMinAlpha) {
            dist[i] = 0;
        }
    }
    const size_t longest = std::max(w, h);
    std::vector<float> line(longest);
    std::vector<float> out(longest);
    std::vector<size_t> v(longest);
    std::vector<float> z(longest + 1);
    for (size_t x = 0; x < w; ++x) {
        for (size_t y = 0; y < h; ++y) {
            line[y] = dist[y * w + x];
        }
        DistanceTransform1D(line.data(), out.data(), h, v, z);
        for (size_t y = 0; y < h; ++y) {
            dist[y * w + x] = out[y];
        }
    }
    for (size_t y = 0; y < h; ++y) {
        DistanceTransform1D(dist.data() + y * w, out.data(), w, v, z);
        std::copy_n(out.data(), w, dist.data() + y * w);
    }
    return dist;
}

// Cobertura da borda a `distance_px` da silhueta (<= 0: debaixo dela).
double OutlineAlpha(const BorderEffect& border, double distance_px) {
    const double width = border.WidthPx();
    if (distance_px >= width + kEdgeRampPx) {
        return 0;
    }
    const double probe = std::clamp(distance_px, kAlphaProbeInsetPx, width - kAlphaProbeInsetPx);
    const double edge = std::clamp((width + kHalfPixelPx - distance_px) / kEdgeRampPx, 0.0, 1.0);
    return border.AlphaAt(probe) * edge;
}

Color32 BorderUnder(Color32 group, Color32 color, double alpha) {
    const double sa = group.a / kChannelMax;
    const double out_a = sa + alpha * (1 - sa);
    if (out_a <= 0) {
        return group;
    }
    const auto mix = [&](uint8_t group_c, uint8_t border_c) {
        const double mixed = (group_c * sa + border_c * alpha * (1 - sa)) / out_a;
        return static_cast<uint8_t>(std::clamp(std::lround(mixed), 0L, 255L));
    };
    Color32 out = group;
    out.r = mix(group.r, color.r);
    out.g = mix(group.g, color.g);
    out.b = mix(group.b, color.b);
    out.a = static_cast<uint8_t>(std::clamp(std::lround(out_a * kChannelMax), 0L, 255L));
    return out;
}

} // namespace

int32_t GroupOutlineReachPx(const BorderEffect& border) noexcept {
    return static_cast<int32_t>(std::ceil(border.WidthPx())) + kOutlineReachSlackPx;
}

int32_t CanvasOutlineReachPx(const Canvas& canvas) noexcept {
    int32_t reach = 0;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->Type() == LayerType::Folder && layer->HasBorder() &&
            IsLayerEffectivelyVisible(canvas, *layer)) {
            reach = std::max(reach, GroupOutlineReachPx(layer->Border()));
        }
    }
    return reach;
}

void ApplyGroupOutline(const Color32* region, int32_t region_width, int32_t region_height,
                       int32_t tile_x0, int32_t tile_y0,
                       const BorderEffect& border, Color32* out_tile) {
    const size_t w = static_cast<size_t>(region_width);
    const size_t h = static_cast<size_t>(region_height);
    std::fill_n(out_tile, Tile::PIXEL_COUNT, Color32::Transparent());
    if (!border.Enabled() || border.Opacity() <= 0 || w == 0 || h == 0) {
        return;
    }

    const std::vector<float> dist_sq = SquaredDistanceToSilhouette(region, w, h);
    const Color32 color = border.Color();
    const double color_alpha = color.a / kChannelMax;
    for (int32_t y = 0; y < Tile::SIZE; ++y) {
        const int32_t ry = tile_y0 + y;
        if (ry < 0 || ry >= region_height) {
            continue;
        }
        for (int32_t x = 0; x < Tile::SIZE; ++x) {
            const int32_t rx = tile_x0 + x;
            if (rx < 0 || rx >= region_width) {
                continue;
            }
            const size_t index = static_cast<size_t>(ry) * w + static_cast<size_t>(rx);
            const Color32 group = region[index];
            Color32& out = out_tile[static_cast<size_t>(y) * Tile::SIZE + static_cast<size_t>(x)];
            out = group;
            if (group.a == kOpaqueAlpha || dist_sq[index] >= kFarSq) {
                continue;   // opaco (a borda some debaixo) ou longe de tudo
            }
            const double d = dist_sq[index] > 0 ? std::sqrt(dist_sq[index]) - kHalfPixelPx : 0;
            const double alpha = OutlineAlpha(border, d) * color_alpha;
            if (alpha > 0) {
                out = BorderUnder(group, color, alpha);
            }
        }
    }
}

} // namespace Draw
