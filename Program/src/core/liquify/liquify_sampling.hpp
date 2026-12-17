#pragma once

// F22 — leitura do original pela reamostragem do liquify (liquify_warp.cpp): a janela de ladrilhos
// já resolvidos e as duas formas de ler um pixel deslocado. No cabeçalho para o laço de pixels
// embutir as chamadas.
#include "liquify_warp.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Draw {

// Ladrilhos do original ao alcance de um ladrilho de saída, resolvidos antes do laço de pixels.
struct LiquifySourceWindow {
    int32_t tx0 = 0;
    int32_t ty0 = 0;
    int32_t cols = 0;
    int32_t rows = 0;
    std::vector<const Tile*> tiles;
    bool any = false;   // algum ladrilho existe na janela

    [[nodiscard]] Color32 At(int32_t x, int32_t y) const noexcept {
        const int32_t col = (x >> Tile::COORD_SHIFT) - tx0;
        const int32_t row = (y >> Tile::COORD_SHIFT) - ty0;
        if (col < 0 || row < 0 || col >= cols || row >= rows) {
            return Color32::Transparent();
        }
        const Tile* tile = tiles[static_cast<size_t>(row) * static_cast<size_t>(cols) + static_cast<size_t>(col)];
        if (!tile) {
            return Color32::Transparent();
        }
        return tile->Data()[((y & Tile::COORD_MASK) << Tile::COORD_SHIFT) | (x & Tile::COORD_MASK)];
    }
};

// Posição de leitura em subpixels: o pixel mais o deslocamento.
[[nodiscard]] inline int32_t LiquifySubpixelPosition(int32_t pixel, float displacement) noexcept {
    return pixel * kLiquifySubpixelOne +
           static_cast<int32_t>(std::floor(displacement * static_cast<float>(kLiquifySubpixelOne)));
}

[[nodiscard]] inline Color32 LiquifySampleNearest(const LiquifySourceWindow& window, int32_t sx, int32_t sy) noexcept {
    const int32_t half = kLiquifySubpixelOne / 2;
    return window.At((sx + half) >> kLiquifySubpixelShift, (sy + half) >> kLiquifySubpixelShift);
}

// Média dos quatro vizinhos com a cor pesada pelo alfa, em inteiros (o mesmo resultado em
// qualquer máquina).
[[nodiscard]] inline Color32 LiquifySampleBilinear(const LiquifySourceWindow& window, int32_t sx, int32_t sy) noexcept {
    const int32_t x0 = sx >> kLiquifySubpixelShift;
    const int32_t y0 = sy >> kLiquifySubpixelShift;
    const uint32_t fx = static_cast<uint32_t>(sx & kLiquifySubpixelMask);
    const uint32_t fy = static_cast<uint32_t>(sy & kLiquifySubpixelMask);
    const Color32 p00 = window.At(x0, y0);
    if (fx == 0 && fy == 0) {
        return p00;   // deslocamento inteiro: o pixel é copiado sem conta
    }
    const std::array<Color32, 4> pixels = {p00, window.At(x0 + 1, y0), window.At(x0, y0 + 1),
                                           window.At(x0 + 1, y0 + 1)};
    const uint32_t one = static_cast<uint32_t>(kLiquifySubpixelOne);
    const std::array<uint32_t, 4> weights = {(one - fx) * (one - fy), fx * (one - fy), (one - fx) * fy,
                                             fx * fy};
    uint32_t alpha_sum = 0;
    uint64_t r_sum = 0;
    uint64_t g_sum = 0;
    uint64_t b_sum = 0;
    for (size_t i = 0; i < pixels.size(); ++i) {
        const uint32_t weighted_alpha = weights[i] * pixels[i].a;
        alpha_sum += weighted_alpha;
        r_sum += static_cast<uint64_t>(weighted_alpha) * pixels[i].r;
        g_sum += static_cast<uint64_t>(weighted_alpha) * pixels[i].g;
        b_sum += static_cast<uint64_t>(weighted_alpha) * pixels[i].b;
    }
    const uint32_t alpha = (alpha_sum + kLiquifyWeightHalf) >> kLiquifyWeightShift;
    if (alpha == 0) {
        return Color32::Transparent();
    }
    const uint64_t half = alpha_sum / 2;
    return Color32(static_cast<uint8_t>((r_sum + half) / alpha_sum),
                   static_cast<uint8_t>((g_sum + half) / alpha_sum),
                   static_cast<uint8_t>((b_sum + half) / alpha_sum), static_cast<uint8_t>(alpha));
}

// Transparência bloqueada: a cor chega, o alfa fica. Onde não chega cor nenhuma, fica o original.
[[nodiscard]] inline Color32 LiquifyKeepAlpha(Color32 moved, Color32 kept) noexcept {
    if (moved.a == 0 || kept.a == 0) {
        return kept;
    }
    return Color32(moved.r, moved.g, moved.b, kept.a);
}

} // namespace Draw
