#pragma once

#include "../../core/tiles/tile.hpp"
#include "../../core/base/types.hpp"
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace Draw {

// Ladrilhos do canvas à espera de recomposição na tela. Cada um guarda o trecho que mudou, em pixels
// do canvas (x1/y1 exclusivos); retângulo vazio = o ladrilho inteiro. Um ladrilho marcado inteiro
// continua inteiro até ser recomposto, mesmo que depois chegue só um trecho.
class PendingDirtyTiles {
public:
    using TileCoord = std::pair<int32_t, int32_t>;

    void MarkWhole(const std::vector<TileCoord>& tiles) {
        for (const TileCoord& tile : tiles) {
            entries_[tile] = RectI();
        }
    }

    // `rects[i]` é o trecho de `tiles[i]`; faltando o retângulo, vale o ladrilho inteiro.
    void MarkRects(const std::vector<TileCoord>& tiles, const std::vector<RectI>& rects) {
        for (size_t i = 0; i < tiles.size(); ++i) {
            const RectI rect = (i < rects.size()) ? rects[i] : RectI();
            const auto [it, inserted] = entries_.try_emplace(tiles[i], rect);
            RectI& pending = it->second;
            if (inserted || pending.IsEmpty()) {
                continue;
            }
            if (rect.IsEmpty()) {
                pending = RectI();
                continue;
            }
            pending.ExpandToInclude(rect.x0, rect.y0);
            pending.ExpandToInclude(rect.x1 - 1, rect.y1 - 1);
        }
    }

    // Cresce cada trecho `reach_px` para todos os lados (dentro de um canvas `width`×`height`),
    // marcando os ladrilhos vizinhos que ele alcança: um efeito que olha em volta (o contorno de
    // pasta) muda pixels fora do que foi pintado. Devolve a área crescida inteira (vazia se nada).
    RectI Grow(int32_t reach_px, int32_t width, int32_t height) {
        RectI total;
        if (reach_px <= 0 || entries_.empty()) {
            return total;
        }
        const std::map<TileCoord, RectI> before = std::move(entries_);
        entries_.clear();
        for (const auto& [tile, rect] : before) {
            const RectI whole(tile.first * Tile::SIZE, tile.second * Tile::SIZE,
                              (tile.first + 1) * Tile::SIZE, (tile.second + 1) * Tile::SIZE);
            const RectI base = rect.IsEmpty() ? whole : rect;
            const RectI grown(std::max(0, base.x0 - reach_px), std::max(0, base.y0 - reach_px),
                              std::min(width, base.x1 + reach_px), std::min(height, base.y1 + reach_px));
            if (grown.IsEmpty()) {
                continue;
            }
            total = total.IsEmpty() ? grown : RectI(std::min(total.x0, grown.x0), std::min(total.y0, grown.y0),
                                                    std::max(total.x1, grown.x1), std::max(total.y1, grown.y1));
            for (int32_t ty = grown.y0 / Tile::SIZE; ty <= (grown.y1 - 1) / Tile::SIZE; ++ty) {
                for (int32_t tx = grown.x0 / Tile::SIZE; tx <= (grown.x1 - 1) / Tile::SIZE; ++tx) {
                    const bool own_whole = (TileCoord{tx, ty} == tile) && rect.IsEmpty();
                    const RectI part(std::max(grown.x0, tx * Tile::SIZE), std::max(grown.y0, ty * Tile::SIZE),
                                     std::min(grown.x1, (tx + 1) * Tile::SIZE), std::min(grown.y1, (ty + 1) * Tile::SIZE));
                    MarkRects({{tx, ty}}, {own_whole ? RectI() : part});
                }
            }
        }
        return total;
    }

    [[nodiscard]] bool Empty() const noexcept { return entries_.empty(); }
    void Clear() noexcept { entries_.clear(); }
    // Tira e devolve os ladrilhos que passam em `ready(tx, ty)`, no máximo `limit`.
    template <class Ready>
    [[nodiscard]] std::map<TileCoord, RectI> Take(size_t limit, const Ready& ready) {
        std::map<TileCoord, RectI> taken;
        for (auto it = entries_.begin(); it != entries_.end() && taken.size() < limit;) {
            const auto next = std::next(it);
            if (ready(it->first.first, it->first.second)) {
                taken.insert(entries_.extract(it));
            }
            it = next;
        }
        return taken;
    }
    [[nodiscard]] const std::map<TileCoord, RectI>& Entries() const noexcept { return entries_; }

private:
    std::map<TileCoord, RectI> entries_;
};

// `tiles` mais os ladrilhos a até `reach_px` deles (dentro de um canvas `width`×`height`).
inline std::set<std::pair<int32_t, int32_t>> WithNeighbourTiles(const std::set<std::pair<int32_t, int32_t>>& tiles,
                                                               int32_t reach_px, int32_t width, int32_t height) {
    if (reach_px <= 0) {
        return tiles;
    }
    const int32_t ring = (reach_px + Tile::SIZE - 1) / Tile::SIZE;
    std::set<std::pair<int32_t, int32_t>> out;
    for (const auto& [tx, ty] : tiles) {
        for (int32_t dy = -ring; dy <= ring; ++dy) {
            for (int32_t dx = -ring; dx <= ring; ++dx) {
                const int32_t nx = tx + dx;
                const int32_t ny = ty + dy;
                if (nx >= 0 && ny >= 0 && nx * Tile::SIZE < width && ny * Tile::SIZE < height) {
                    out.emplace(nx, ny);
                }
            }
        }
    }
    return out;
}

} // namespace Draw
