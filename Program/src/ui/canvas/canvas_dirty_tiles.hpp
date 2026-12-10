#pragma once

#include "../../core/types.hpp"
#include <cstdint>
#include <map>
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

    [[nodiscard]] bool Empty() const noexcept { return entries_.empty(); }
    void Clear() noexcept { entries_.clear(); }
    [[nodiscard]] const std::map<TileCoord, RectI>& Entries() const noexcept { return entries_; }

private:
    std::map<TileCoord, RectI> entries_;
};

} // namespace Draw
