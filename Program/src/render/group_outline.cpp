#include "group_outline.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

// Contorno de grupo: a silhueta é a união de tudo que a pasta desenhou. Uma transformada de
// distância por varredura (chamfer) dá, para cada pixel fora da silhueta, a distância até ela em O(n).
// A cobertura da borda sai de BorderEffect::AlphaAt — a MESMA conta da borda do pincel.

namespace Draw {

namespace {

// Distância em 1/16 de pixel; a diagonal é 23/16 ≈ √2.
inline constexpr uint32_t kDistScale = 16;
inline constexpr uint32_t kDistStraight = 16;
inline constexpr uint32_t kDistDiagonal = 23;
inline constexpr uint32_t kDistInfinite = 0xFFFFFFu;
inline constexpr uint8_t kSilhouetteMinAlpha = 8;

} // namespace

void ApplyGroupOutline(const Color32* region, int32_t region_width, int32_t region_height,
                       int32_t tile_x0, int32_t tile_y0,
                       const BorderEffect& border, Color32* out_tile) {
    const size_t w = static_cast<size_t>(region_width);
    const size_t h = static_cast<size_t>(region_height);
    std::fill_n(out_tile, Tile::PIXEL_COUNT, Color32::Transparent());
    if (!border.Enabled() || border.Opacity() <= 0 || w == 0 || h == 0) {
        return;
    }

    std::vector<uint32_t> dist(w * h, kDistInfinite);
    for (size_t y = 0; y < h; ++y) {
        for (size_t x = 0; x < w; ++x) {
            if (region[y * w + x].a >= kSilhouetteMinAlpha) {
                dist[y * w + x] = 0;
            }
        }
    }

    // Idas e vindas: cada pixel olha só os 4 vizinhos já resolvidos de uma varredura.
    for (size_t y = 0; y < h; ++y) {
        for (size_t x = 0; x < w; ++x) {
            uint32_t best = dist[y * w + x];
            const size_t row = y * w;
            if (x > 0) {
                best = std::min(best, dist[row + x - 1] + kDistStraight);
            }
            if (y > 0) {
                const size_t above = (y - 1) * w;
                best = std::min(best, dist[above + x] + kDistStraight);
                if (x > 0) {
                    best = std::min(best, dist[above + x - 1] + kDistDiagonal);
                }
                if (x + 1 < w) {
                    best = std::min(best, dist[above + x + 1] + kDistDiagonal);
                }
            }
            dist[row + x] = best;
        }
    }
    for (size_t y = h; y-- > 0;) {
        for (size_t x = w; x-- > 0;) {
            uint32_t best = dist[y * w + x];
            const size_t row = y * w;
            if (x + 1 < w) {
                best = std::min(best, dist[row + x + 1] + kDistStraight);
            }
            if (y + 1 < h) {
                const size_t below = (y + 1) * w;
                best = std::min(best, dist[below + x] + kDistStraight);
                if (x > 0) {
                    best = std::min(best, dist[below + x - 1] + kDistDiagonal);
                }
                if (x + 1 < w) {
                    best = std::min(best, dist[below + x + 1] + kDistDiagonal);
                }
            }
            dist[row + x] = best;
        }
    }

    const Color32 color = border.Color();
    const double color_alpha = color.a / 255.0;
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
            const uint32_t d = dist[index];
            if (d == 0 || d == kDistInfinite) {
                out_tile[static_cast<size_t>(y) * Tile::SIZE + static_cast<size_t>(x)] = group;
                continue;
            }
            const double alpha = border.AlphaAt(static_cast<double>(d) / kDistScale) * color_alpha;
            if (alpha <= 0) {
                out_tile[static_cast<size_t>(y) * Tile::SIZE + static_cast<size_t>(x)] = group;
                continue;
            }
            const double sa = group.a / 255.0;
            const double out_a = sa + alpha * (1 - sa);
            Color32 out = group;
            if (out_a > 0) {
                out.a = static_cast<uint8_t>(std::clamp(std::lround(out_a * 255), 0L, 255L));
                for (int c = 0; c < 3; ++c) {
                    const uint8_t group_c = (c == 0) ? group.r : (c == 1) ? group.g : group.b;
                    const uint8_t border_c = (c == 0) ? color.r : (c == 1) ? color.g : color.b;
                    const double mixed = (group_c * sa + border_c * alpha * (1 - sa)) / out_a;
                    const uint8_t result = static_cast<uint8_t>(std::clamp(std::lround(mixed), 0L, 255L));
                    if (c == 0) out.r = result;
                    else if (c == 1) out.g = result;
                    else out.b = result;
                }
            }
            out_tile[static_cast<size_t>(y) * Tile::SIZE + static_cast<size_t>(x)] = out;
        }
    }
}

} // namespace Draw
