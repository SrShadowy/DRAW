#include "coop_move.hpp"
#include "coop_tiles.hpp"

#include <algorithm>

#include <zlib.h>

namespace Draw::Coop {

ShiftResult ClipShifted(const SparseGrid& before, SparseGrid& after, int32_t cols, int32_t rows) {
    ShiftResult result;
    std::vector<std::pair<int32_t, int32_t>> outside;
    const auto collect = [&](const SparseGrid& grid, bool clip) {
        for (const auto& [key, tile] : grid.Tiles()) {
            const int32_t tx = SparseGrid::KeyToTileX(key);
            const int32_t ty = SparseGrid::KeyToTileY(key);
            const bool inside = tx >= 0 && ty >= 0 && tx < cols && ty < rows;
            if (!inside && clip) {
                outside.emplace_back(tx, ty);
            }
            if (!tile || tile->IsCompletelyTransparent()) {
                continue;
            }
            if (inside) {
                result.changed.emplace_back(tx, ty);
            } else {
                result.lossless = false;
            }
        }
    };
    collect(before, false);
    collect(after, true);
    for (const auto& [tx, ty] : outside) {
        after.RemoveTile(tx, ty);
    }
    std::sort(result.changed.begin(), result.changed.end());
    result.changed.erase(std::unique(result.changed.begin(), result.changed.end()), result.changed.end());
    return result;
}

ShiftCrc CrcOfShift(const SparseGrid& grid, const std::vector<std::pair<int32_t, int32_t>>& tiles) {
    ShiftCrc result;
    result.tiles.assign(tiles.size(), 0);
    const int count = static_cast<int>(tiles.size());
    #pragma omp parallel for num_threads(EncodeThreads()) if(count >= kParallelEncodeMinTiles)
    for (int i = 0; i < count; ++i) {
        const auto [tx, ty] = tiles[static_cast<size_t>(i)];
        const Tile* tile = grid.GetTile(tx, ty);
        result.tiles[static_cast<size_t>(i)] = tile && !tile->IsCompletelyTransparent() ? TileCrc32(*tile) : 0;
    }
    uLong whole = crc32(0L, Z_NULL, 0);
    const auto add = [&whole](uint32_t value) {
        constexpr int kBits = 8;
        Bytef bytes[sizeof(value)];
        for (size_t i = 0; i < sizeof(value); ++i) {
            bytes[i] = static_cast<Bytef>(value >> (kBits * static_cast<int>(i)));
        }
        whole = crc32(whole, bytes, static_cast<uInt>(sizeof(bytes)));
    };
    for (size_t i = 0; i < tiles.size(); ++i) {
        add(static_cast<uint32_t>(tiles[i].first));
        add(static_cast<uint32_t>(tiles[i].second));
        add(result.tiles[i]);
    }
    result.whole = static_cast<uint32_t>(whole);
    return result;
}

} // namespace Draw::Coop
