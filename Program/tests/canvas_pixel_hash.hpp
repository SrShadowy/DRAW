#pragma once

// Hash de todos os pixels de dentro do canvas, de todas as camadas, ladrilho a ladrilho. Igualdade
// igual à do laço com GetPixel em cada pixel (ladrilho ausente = pixels zerados), só que pulando o
// vazio: ladrilho ausente ou zerado na parte visível não entra no hash. Para testes que comparam
// documentos várias vezes por segundo (o laço por pixel custava 20 ms em 8 camadas de 1920×1080).
#include "../src/core/canvas/canvas.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace Draw::TestHash {

inline constexpr uint64_t kFnvOffset = 1469598103934665603ULL;
inline constexpr uint64_t kFnvPrime = 1099511628211ULL;

inline void Mix(uint64_t& h, uint64_t v) noexcept {
    h = (h ^ v) * kFnvPrime;
}

// A parte visível do ladrilho (cols × rows a partir do canto) tem algum byte diferente de zero?
inline bool HasContent(const Tile& tile, int32_t cols, int32_t rows) noexcept {
    for (int32_t y = 0; y < rows; ++y) {
        const Color32* row = tile.Data() + static_cast<size_t>(y) * Tile::SIZE;
        for (int32_t x = 0; x < cols; ++x) {
            if (row[x].r | row[x].g | row[x].b | row[x].a) {
                return true;
            }
        }
    }
    return false;
}

inline uint64_t HashCanvasPixels(const Canvas& canvas) {
    uint64_t h = kFnvOffset;
    const int32_t tiles_x = (canvas.Width() + Tile::SIZE - 1) / Tile::SIZE;
    const int32_t tiles_y = (canvas.Height() + Tile::SIZE - 1) / Tile::SIZE;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        Mix(h, static_cast<uint64_t>(layer->Id()));
        for (int32_t ty = 0; ty < tiles_y; ++ty) {
            for (int32_t tx = 0; tx < tiles_x; ++tx) {
                const Tile* tile = layer->Grid().GetTile(tx, ty);
                const int32_t cols = std::min(Tile::SIZE, canvas.Width() - tx * Tile::SIZE);
                const int32_t rows = std::min(Tile::SIZE, canvas.Height() - ty * Tile::SIZE);
                if (!tile || !HasContent(*tile, cols, rows)) {
                    continue;
                }
                Mix(h, SparseGrid::MakeKey(tx, ty));
                for (int32_t y = 0; y < rows; ++y) {
                    const Color32* row = tile->Data() + static_cast<size_t>(y) * Tile::SIZE;
                    for (int32_t x = 0; x < cols; ++x) {
                        Mix(h, (uint64_t(row[x].r) << 24) | (uint64_t(row[x].g) << 16) | (uint64_t(row[x].b) << 8) |
                                   row[x].a);
                    }
                }
            }
        }
    }
    return h;
}

} // namespace Draw::TestHash
