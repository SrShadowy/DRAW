#include "liquify_field.hpp"
#include "../tiles/sparse_grid.hpp"
#include <algorithm>
#include <cstring>
#include <utility>

namespace Draw {

namespace {

// Parte de `region` que cai no bloco (btx, bty), em nós locais do bloco e em nós globais.
struct BlockSpan {
    int32_t gx0 = 0;     // primeiro nó global da faixa
    int32_t gy0 = 0;
    int32_t width = 0;   // nós por linha
    int32_t height = 0;
    int32_t local_x = 0; // posição do primeiro nó dentro do bloco
    int32_t local_y = 0;
};

[[nodiscard]] BlockSpan SpanInBlock(const RectI& region, int32_t btx, int32_t bty) noexcept {
    const int32_t block_x0 = btx * kLiquifyNodesPerTile;
    const int32_t block_y0 = bty * kLiquifyNodesPerTile;
    BlockSpan span;
    span.gx0 = std::max(region.x0, block_x0);
    span.gy0 = std::max(region.y0, block_y0);
    span.width = std::min(region.x1, block_x0 + kLiquifyNodesPerTile) - span.gx0;
    span.height = std::min(region.y1, block_y0 + kLiquifyNodesPerTile) - span.gy0;
    span.local_x = span.gx0 - block_x0;
    span.local_y = span.gy0 - block_y0;
    return span;
}

[[nodiscard]] size_t LocalIndex(int32_t local_x, int32_t local_y) noexcept {
    return static_cast<size_t>(local_y) * static_cast<size_t>(kLiquifyNodesPerTile) +
           static_cast<size_t>(local_x);
}

[[nodiscard]] bool IsAllZero(const LiquifyField::NodeTile& tile) noexcept {
    const auto is_zero = [](float v) { return v == kLiquifyNoShift; };
    return std::all_of(tile.dx.begin(), tile.dx.end(), is_zero) &&
           std::all_of(tile.dy.begin(), tile.dy.end(), is_zero);
}

// A faixa do bloco de memória contínua tem algum nó fora de zero?
[[nodiscard]] bool SpanHasValue(const LiquifyNodeBlock& block, const BlockSpan& span) noexcept {
    for (int32_t row = 0; row < span.height; ++row) {
        const size_t at = block.Index(span.gx0, span.gy0 + row);
        for (int32_t col = 0; col < span.width; ++col) {
            if (block.dx[at + static_cast<size_t>(col)] != kLiquifyNoShift ||
                block.dy[at + static_cast<size_t>(col)] != kLiquifyNoShift) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

void LiquifyNodeBlock::Reset(const RectI& region) {
    nodes = region;
    const size_t count = region.IsEmpty()
        ? 0
        : static_cast<size_t>(region.Width()) * static_cast<size_t>(region.Height());
    dx.assign(count, kLiquifyNoShift);
    dy.assign(count, kLiquifyNoShift);
}

LiquifyField LiquifyField::Scaled(double factor) const {
    if (factor == 1) {
        return *this;
    }
    LiquifyField scaled;
    if (factor == 0) {
        return scaled;
    }
    const float by = static_cast<float>(factor);
    for (const auto& [key, tile] : tiles_) {
        auto copy = std::make_shared<NodeTile>();
        for (size_t i = 0; i < kLiquifyNodeCount; ++i) {
            copy->dx[i] = tile->dx[i] * by;
            copy->dy[i] = tile->dy[i] * by;
        }
        scaled.tiles_.emplace(key, std::move(copy));
    }
    return scaled;
}

void LiquifyField::Gather(const RectI& region, LiquifyNodeBlock& out) const {
    out.Reset(region);
    if (region.IsEmpty() || tiles_.empty()) {
        return;
    }
    const int32_t btx0 = region.x0 >> kLiquifyNodeTileShift;
    const int32_t bty0 = region.y0 >> kLiquifyNodeTileShift;
    const int32_t btx1 = (region.x1 - 1) >> kLiquifyNodeTileShift;
    const int32_t bty1 = (region.y1 - 1) >> kLiquifyNodeTileShift;
    for (int32_t bty = bty0; bty <= bty1; ++bty) {
        for (int32_t btx = btx0; btx <= btx1; ++btx) {
            const auto it = tiles_.find(SparseGrid::MakeKey(btx, bty));
            if (it == tiles_.end()) {
                continue;
            }
            const NodeTile& tile = *it->second;
            const BlockSpan span = SpanInBlock(region, btx, bty);
            const size_t row_bytes = static_cast<size_t>(span.width) * sizeof(float);
            for (int32_t row = 0; row < span.height; ++row) {
                const size_t from = LocalIndex(span.local_x, span.local_y + row);
                const size_t to = out.Index(span.gx0, span.gy0 + row);
                std::memcpy(&out.dx[to], &tile.dx[from], row_bytes);
                std::memcpy(&out.dy[to], &tile.dy[from], row_bytes);
            }
        }
    }
}

void LiquifyField::Scatter(const LiquifyNodeBlock& block, const RectI& region) {
    if (region.IsEmpty()) {
        return;
    }
    const int32_t btx0 = region.x0 >> kLiquifyNodeTileShift;
    const int32_t bty0 = region.y0 >> kLiquifyNodeTileShift;
    const int32_t btx1 = (region.x1 - 1) >> kLiquifyNodeTileShift;
    const int32_t bty1 = (region.y1 - 1) >> kLiquifyNodeTileShift;
    for (int32_t bty = bty0; bty <= bty1; ++bty) {
        for (int32_t btx = btx0; btx <= btx1; ++btx) {
            const uint64_t key = SparseGrid::MakeKey(btx, bty);
            const BlockSpan span = SpanInBlock(region, btx, bty);
            auto it = tiles_.find(key);
            if (it == tiles_.end()) {
                if (!SpanHasValue(block, span)) {
                    continue;   // zero sobre zero: não cria bloco
                }
                it = tiles_.emplace(key, std::make_shared<NodeTile>()).first;
            } else if (it->second.use_count() > 1) {
                it->second = std::make_shared<NodeTile>(*it->second);   // dividido com uma cópia do campo
            }
            NodeTile& tile = *it->second;
            const size_t row_bytes = static_cast<size_t>(span.width) * sizeof(float);
            for (int32_t row = 0; row < span.height; ++row) {
                const size_t to = LocalIndex(span.local_x, span.local_y + row);
                const size_t from = block.Index(span.gx0, span.gy0 + row);
                std::memcpy(&tile.dx[to], &block.dx[from], row_bytes);
                std::memcpy(&tile.dy[to], &block.dy[from], row_bytes);
            }
            if (IsAllZero(tile)) {
                tiles_.erase(it);
            }
        }
    }
}

} // namespace Draw
