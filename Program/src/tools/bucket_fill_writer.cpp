#include "bucket_fill_writer.hpp"
#include <utility>
#include <algorithm>
#include <memory>

namespace Draw {

namespace {

constexpr uint32_t kChannelMax = 255;
constexpr uint32_t kFullCoverage = kChannelMax;
constexpr uint32_t kNeighborhoodCells = 9;   // 3×3 da borda suave

[[nodiscard]] uint32_t Div255(uint32_t v) noexcept {
    return (v + kChannelMax / 2) / kChannelMax;
}

[[nodiscard]] uint8_t LerpChannel(uint32_t from, uint32_t to, uint32_t weight) noexcept {
    return static_cast<uint8_t>(Div255(from * (kChannelMax - weight) + to * weight));
}

// Cobre `dst` com `fill` na cobertura `coverage` (0–255), em alfa direto. Com transparência bloqueada
// o alfa fica e só a cor anda até `fill`; pixel transparente não muda. Devolve false se não há o que
// escrever.
bool ComposeFill(Color32& dst, Color32 fill, uint32_t coverage, bool lock_alpha) noexcept {
    const uint32_t src_a = Div255(fill.a * coverage);
    if (lock_alpha) {
        if (dst.a == 0) {
            return false;
        }
        dst.r = LerpChannel(dst.r, fill.r, src_a);
        dst.g = LerpChannel(dst.g, fill.g, src_a);
        dst.b = LerpChannel(dst.b, fill.b, src_a);
        return true;
    }
    const uint32_t keep = kChannelMax - src_a;
    const uint32_t out_a = src_a + Div255(dst.a * keep);
    if (out_a == 0) {
        return false;
    }
    const uint32_t denom = out_a * kChannelMax;
    const auto channel = [&](uint32_t src, uint32_t under) {
        const uint32_t num = src * src_a * kChannelMax + under * dst.a * keep;
        return static_cast<uint8_t>((num + denom / 2) / denom);
    };
    dst = Color32(channel(fill.r, dst.r), channel(fill.g, dst.g), channel(fill.b, dst.b),
                  static_cast<uint8_t>(out_a));
    return true;
}

// F63: a cor transparente apaga — tira `coverage` do alfa, sem mexer na cor. Devolve false se não muda.
bool EraseCoverage(Color32& dst, uint32_t coverage) noexcept {
    if (dst.a == 0) {
        return false;
    }
    dst.a = static_cast<uint8_t>(Div255(dst.a * (kChannelMax - coverage)));
    if (dst.a == 0) {
        dst = Color32::Transparent();
    }
    return true;
}

// F25: branco revela e cinza esconde pela metade também em cima do que já estava escondido.
void MoveMaskValue(Color32& dst, uint8_t hide_target, uint32_t coverage) noexcept {
    const uint8_t hide = LerpChannel(dst.a, hide_target, coverage);
    dst = hide == 0 ? Color32::Transparent() : Color32(0, 0, 0, hide);
}

// Escrita da região. Guarda o tile original antes da primeira escrita nele (desfazer) e só cria tile
// quando há o que escrever.
class FillWriter {
public:
    FillWriter(SparseGrid& grid, Color32 fill, FillRule rule,
               std::unordered_map<uint64_t, TilePtr>* out_old_tiles)
        : grid_(grid), fill_(fill), rule_(rule), out_old_tiles_(out_old_tiles) {}

    // Cobertura cheia sem bloqueio escreve sempre, como o balde fazia antes das opções; os demais
    // casos só quando o pixel muda.
    bool Write(int32_t x, int32_t y, uint32_t coverage) {
        if (rule_ != FillRule::KeepAlpha && coverage == kFullCoverage) {
            Store(x, y, fill_);
            return true;
        }
        const Color32 before = Read(x, y);
        Color32 after = before;
        if (rule_ == FillRule::MaskValue) {
            MoveMaskValue(after, fill_.a, coverage);
        } else if (!ComposeFill(after, fill_, coverage, rule_ == FillRule::KeepAlpha)) {
            return false;
        }
        if (after == before) {
            return false;
        }
        Store(x, y, after);
        return true;
    }

    // F63: como Write, mas a cor transparente com cobertura parcial apaga em proporção.
    bool WriteCoverage(int32_t x, int32_t y, uint32_t coverage) {
        if (fill_.a != 0 || rule_ != FillRule::Paint || coverage == kFullCoverage) {
            return Write(x, y, coverage);
        }
        const Color32 before = Read(x, y);
        Color32 after = before;
        if (!EraseCoverage(after, coverage) || after == before) {
            return false;
        }
        Store(x, y, after);
        return true;
    }

    // Cobertura cheia sem bloqueio num trecho [x0, x1] da linha y: escrita direta na linha do tile.
    void FillSpan(int32_t x0, int32_t x1, int32_t y) {
        int32_t x = x0;
        while (x <= x1) {
            const int32_t lx = x & 255;
            const int32_t count = std::min(x1 - x + 1, Tile::SIZE - lx);
            Tile* tile = TileFor(x >> 8, y >> 8);
            std::fill_n(tile->Data() + static_cast<size_t>(y & 255) * Tile::SIZE + lx, count, fill_);
            tile->MarkDirty();
            x += count;
        }
    }

private:
    [[nodiscard]] Color32 Read(int32_t x, int32_t y) noexcept {
        const Tile* tile = std::as_const(grid_).GetTile(x >> 8, y >> 8);
        return tile ? tile->GetPixel(x & 255, y & 255) : Color32::Transparent();
    }

    // Tile de escrita (guarda o original antes da primeira escrita nele).
    Tile* TileFor(int32_t tx, int32_t ty) {
        if (tx != last_tx_ || ty != last_ty_ || !tile_) {
            last_tx_ = tx;
            last_ty_ = ty;
            if (out_old_tiles_) {
                const uint64_t key = SparseGrid::MakeKey(tx, ty);
                if (out_old_tiles_->find(key) == out_old_tiles_->end()) {
                    (*out_old_tiles_)[key] = grid_.SnapshotTile(key);
                }
            }
            tile_ = grid_.GetOrCreateTile(tx, ty);
        }
        return tile_;
    }

    void Store(int32_t x, int32_t y, Color32 color) {
        Tile* tile = TileFor(x >> 8, y >> 8);
        tile->SetPixel(x & 255, y & 255, color);
        tile->MarkDirty();
    }

    SparseGrid& grid_;
    Color32 fill_;
    FillRule rule_;
    std::unordered_map<uint64_t, TilePtr>* out_old_tiles_;
    Tile* tile_ = nullptr;
    int32_t last_tx_ = -999999;
    int32_t last_ty_ = -999999;
};

} // namespace

RectI WriteBucketRegion(SparseGrid& grid, const Selection& sel, const FillMask& region, Color32 fill,
                        bool antialias, FillRule rule, bool grew,
                        std::unordered_map<uint64_t, TilePtr>* out_old_tiles) {
    RectI dirty;
    if (region.IsEmpty()) {
        return dirty;
    }
    RectI area = region.SetBounds();
    FillWriter writer(grid, fill, rule, out_old_tiles);
    // Caminho comum (o de antes das opções): cobertura cheia, trecho a trecho. Só a região que cresceu
    // pode sair da seleção; a detectada já respeita a seleção.
    if (!antialias && rule != FillRule::KeepAlpha && (!grew || !sel.HasSelection())) {
        for (int32_t y = area.y0; y < area.y1; ++y) {
            int32_t run_x0 = 0;
            int32_t run_x1 = 0;
            for (int32_t x = area.x0; region.NextRun(y, x, area.x1, run_x0, run_x1); x = run_x1 + 1) {
                writer.FillSpan(run_x0, run_x1, y);
                dirty.ExpandToInclude(run_x0, y);
                dirty.ExpandToInclude(run_x1, y);
            }
        }
        return dirty;
    }
    if (antialias) {
        const RectI extent = region.Extent();
        area = RectI(std::max(extent.x0, area.x0 - 1), std::max(extent.y0, area.y0 - 1),
                     std::min(extent.x1, area.x1 + 1), std::min(extent.y1, area.y1 + 1));
    }
    for (int32_t y = area.y0; y < area.y1; ++y) {
        for (int32_t x = area.x0; x < area.x1; ++x) {
            uint32_t coverage = 0;
            if (region.Get(x, y)) {
                coverage = kFullCoverage;
            } else if (antialias) {
                coverage = static_cast<uint32_t>(region.NeighborCount(x, y)) * kFullCoverage / kNeighborhoodCells;
            }
            if (coverage == 0 || (sel.HasSelection() && !sel.IsSelected(x, y))) {
                continue;
            }
            if (writer.Write(x, y, coverage)) {
                dirty.ExpandToInclude(x, y);
            }
        }
    }
    return dirty;
}

RectI WriteBucketCoverage(SparseGrid& grid, const Selection& sel, const RectI& area,
                          const CoverageRowFn& coverage_row, Color32 fill, FillRule rule,
                          std::unordered_map<uint64_t, TilePtr>* out_old_tiles) {
    RectI dirty;
    if (area.IsEmpty()) {
        return dirty;
    }
    FillWriter writer(grid, fill, rule, out_old_tiles);
    // Trechos inteiros sem seleção nem bloqueio vão direto na linha do tile, como o balde.
    const bool spans = rule != FillRule::KeepAlpha && !sel.HasSelection();
    std::vector<uint8_t> row;
    for (int32_t y = area.y0; y < area.y1; ++y) {
        coverage_row(y, row);
        const int32_t width = static_cast<int32_t>(row.size());
        for (int32_t i = 0; i < width; ++i) {
            const uint32_t coverage = row[static_cast<size_t>(i)];
            const int32_t x = area.x0 + i;
            if (spans && coverage == kFullCoverage) {
                int32_t end = i;
                while (end + 1 < width && row[static_cast<size_t>(end) + 1] == kFullCoverage) {
                    ++end;
                }
                writer.FillSpan(x, area.x0 + end, y);
                dirty.ExpandToInclude(x, y);
                dirty.ExpandToInclude(area.x0 + end, y);
                i = end;
                continue;
            }
            if (coverage == 0 || (sel.HasSelection() && !sel.IsSelected(x, y))) {
                continue;
            }
            if (writer.WriteCoverage(x, y, coverage)) {
                dirty.ExpandToInclude(x, y);
            }
        }
    }
    return dirty;
}

} // namespace Draw
