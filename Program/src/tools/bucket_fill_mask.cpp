#include "bucket_fill_mask.hpp"
#include <algorithm>
#include <bit>
#include <climits>
#include <cstdlib>

namespace Draw {

FillMask::FillMask(int32_t x0, int32_t y0, int32_t width, int32_t height)
    : x0_(x0), y0_(y0), width_(std::max(0, width)), height_(std::max(0, height)) {
    const size_t total = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    bits_.assign((total + kWordBits - 1) / kWordBits, 0);
}

void FillMask::Set(int32_t x, int32_t y) noexcept {
    if (!Contains(x, y)) {
        return;
    }
    const size_t idx = Index(x, y);
    bits_[idx / kWordBits] |= (uint64_t{1} << (idx % kWordBits));
    set_bounds_.ExpandToInclude(x, y);
}

void FillMask::SetSpan(int32_t x0, int32_t x1, int32_t y) noexcept {
    x0 = std::max(x0, x0_);
    x1 = std::min(x1, x0_ + width_ - 1);
    if (x0 > x1 || y < y0_ || y >= y0_ + height_) {
        return;
    }
    size_t idx = Index(x0, y);
    const size_t end = Index(x1, y) + 1;
    while (idx < end) {
        const size_t bit = idx % kWordBits;
        const size_t count = std::min(kWordBits - bit, end - idx);
        const uint64_t ones = (count == kWordBits) ? ~uint64_t{0} : ((uint64_t{1} << count) - 1);
        bits_[idx / kWordBits] |= (ones << bit);
        idx += count;
    }
    set_bounds_.ExpandToInclude(x0, y);
    set_bounds_.ExpandToInclude(x1, y);
}

void FillMask::ClearSpan(int32_t x0, int32_t x1, int32_t y) noexcept {
    x0 = std::max(x0, x0_);
    x1 = std::min(x1, x0_ + width_ - 1);
    if (x0 > x1 || y < y0_ || y >= y0_ + height_) {
        return;
    }
    size_t idx = Index(x0, y);
    const size_t end = Index(x1, y) + 1;
    while (idx < end) {
        const size_t bit = idx % kWordBits;
        const size_t count = std::min(kWordBits - bit, end - idx);
        const uint64_t ones = (count == kWordBits) ? ~uint64_t{0} : ((uint64_t{1} << count) - 1);
        bits_[idx / kWordBits] &= ~(ones << bit);
        idx += count;
    }
}

size_t FillMask::FindBit(size_t idx, size_t end, bool value) const noexcept {
    while (idx < end) {
        uint64_t word = bits_[idx / kWordBits];
        if (!value) {
            word = ~word;
        }
        word &= (~uint64_t{0} << (idx % kWordBits));
        if (word != 0) {
            const size_t found = (idx / kWordBits) * kWordBits + static_cast<size_t>(std::countr_zero(word));
            return std::min(found, end);
        }
        idx = (idx / kWordBits + 1) * kWordBits;
    }
    return end;
}

bool FillMask::NextRun(int32_t y, int32_t from, int32_t limit, int32_t& run_x0, int32_t& run_x1) const noexcept {
    from = std::max(from, x0_);
    limit = std::min(limit, x0_ + width_);
    if (from >= limit || y < y0_ || y >= y0_ + height_) {
        return false;
    }
    const size_t row = Index(x0_, y);
    const size_t end = Index(limit - 1, y) + 1;
    const size_t first = FindBit(Index(from, y), end, true);
    if (first == end) {
        return false;
    }
    const size_t stop = FindBit(first, end, false);
    run_x0 = x0_ + static_cast<int32_t>(first - row);
    run_x1 = x0_ + static_cast<int32_t>(stop - row) - 1;
    return true;
}

void FillMask::UnionWith(const FillMask& other) noexcept {
    const RectI& box = other.SetBounds();
    for (int32_t y = box.y0; y < box.y1; ++y) {
        int32_t run_x0 = 0;
        int32_t run_x1 = 0;
        for (int32_t x = box.x0; other.NextRun(y, x, box.x1, run_x0, run_x1); x = run_x1 + 1) {
            SetSpan(run_x0, run_x1, y);
        }
    }
}

void FillMask::IntersectWith(const FillMask& other) noexcept {
    const RectI box = set_bounds_;
    for (int32_t y = box.y0; y < box.y1; ++y) {
        int32_t run_x0 = 0;
        int32_t run_x1 = 0;
        for (int32_t x = box.x0; NextRun(y, x, box.x1, run_x0, run_x1); x = run_x1 + 1) {
            for (int32_t rx = run_x0; rx <= run_x1; ++rx) {
                if (!other.Get(rx, y)) {
                    ClearSpan(rx, rx, y);
                }
            }
        }
    }
}

bool FillMask::ContainedIn(const FillMask& other) const noexcept {
    const RectI& box = set_bounds_;
    for (int32_t y = box.y0; y < box.y1; ++y) {
        int32_t run_x0 = 0;
        int32_t run_x1 = 0;
        for (int32_t x = box.x0; NextRun(y, x, box.x1, run_x0, run_x1); x = run_x1 + 1) {
            for (int32_t rx = run_x0; rx <= run_x1; ++rx) {
                if (!other.Get(rx, y)) {
                    return false;
                }
            }
        }
    }
    return true;
}

int FillMask::NeighborCount(int32_t x, int32_t y) const noexcept {
    int count = 0;
    for (int32_t dy = -1; dy <= 1; ++dy) {
        for (int32_t dx = -1; dx <= 1; ++dx) {
            if ((dx != 0 || dy != 0) && Get(x + dx, y + dy)) {
                ++count;
            }
        }
    }
    return count;
}

namespace {

// Maior w com w² + dy² ≤ r², para dy em [0, r] (meia-largura do disco em cada linha).
std::vector<int32_t> DiskHalfWidths(int32_t radius) {
    std::vector<int32_t> half_width(static_cast<size_t>(radius) + 1);
    for (int32_t dy = 0; dy <= radius; ++dy) {
        int32_t w = 0;
        while ((w + 1) * (w + 1) + dy * dy <= radius * radius) {
            ++w;
        }
        half_width[static_cast<size_t>(dy)] = w;
    }
    return half_width;
}

// Linhas de distância horizontal até a fonte mais próxima na própria linha, limitadas a r + 1, para
// as 2r + 1 linhas em volta da linha avaliada (anel). Uma fonte está a até r px de (x, y) se, para
// algum dy, a distância horizontal na linha y + dy cabe na meia-largura do disco nessa linha.
class DiskProbe {
public:
    DiskProbe(const FillMask& mask, bool grow, int32_t radius, int32_t x0, int32_t x1)
        : mask_(mask), grow_(grow), radius_(radius), cap_(radius + 1), ring_rows_(2 * radius + 1),
          x0_(x0), cols_(x1 - x0),
          ring_(static_cast<size_t>(ring_rows_) * static_cast<size_t>(x1 - x0)),
          ring_row_(static_cast<size_t>(ring_rows_), kNoRow),
          half_width_(DiskHalfWidths(radius)) {}

    // Há fonte a até `radius` px de (x, y)?
    [[nodiscard]] bool Near(int32_t x, int32_t y) {
        const RectI extent = mask_.Extent();
        for (int32_t dy = -radius_; dy <= radius_; ++dy) {
            const int32_t yy = y + dy;
            if (yy < extent.y0 || yy >= extent.y1) {
                continue;
            }
            if (Row(yy)[x - x0_] <= half_width_[static_cast<size_t>(std::abs(dy))]) {
                return true;
            }
        }
        return false;
    }

private:
    static constexpr int32_t kNoRow = INT32_MIN;

    [[nodiscard]] bool IsSource(int32_t x, int32_t y) const noexcept {
        // Crescer parte dos pixels ligados; contrair, dos desligados DENTRO do retângulo.
        return grow_ ? mask_.Get(x, y) : (mask_.Contains(x, y) && !mask_.Get(x, y));
    }

    const int32_t* Row(int32_t y) {
        const size_t slot = static_cast<size_t>(((y % ring_rows_) + ring_rows_) % ring_rows_);
        int32_t* row = ring_.data() + slot * static_cast<size_t>(cols_);
        if (ring_row_[slot] == y) {
            return row;
        }
        ring_row_[slot] = y;
        int32_t dist = cap_;
        for (int32_t i = 0; i < cols_; ++i) {
            dist = IsSource(x0_ + i, y) ? 0 : std::min(dist + 1, cap_);
            row[i] = dist;
        }
        dist = cap_;
        for (int32_t i = cols_ - 1; i >= 0; --i) {
            dist = (row[i] == 0) ? 0 : std::min(dist + 1, cap_);
            row[i] = std::min(row[i], dist);
        }
        return row;
    }

    const FillMask& mask_;
    bool grow_;
    int32_t radius_;
    int32_t cap_;
    int32_t ring_rows_;
    int32_t x0_;
    int32_t cols_;
    std::vector<int32_t> ring_;
    std::vector<int32_t> ring_row_;
    std::vector<int32_t> half_width_;
};

} // namespace

FillMask SealGaps(const FillMask& fillable, int32_t radius) {
    FillMask sealed = fillable;
    if (radius <= 0) {
        return sealed;
    }
    const std::vector<int32_t> half_width = DiskHalfWidths(radius);
    const RectI extent = fillable.Extent();
    const auto clear_disk = [&](int32_t cx, int32_t cy) {
        for (int32_t dy = -radius; dy <= radius; ++dy) {
            const int32_t w = half_width[static_cast<size_t>(std::abs(dy))];
            sealed.ClearSpan(cx - w, cx + w, cy + dy);
        }
    };
    // Percorre só os trechos desligados de cada linha; cada pixel desligado com vizinho (4) ligado apaga
    // o disco em volta.
    for (int32_t y = extent.y0; y < extent.y1; ++y) {
        int32_t x = extent.x0;
        int32_t run_x0 = 0;
        int32_t run_x1 = 0;
        while (x < extent.x1) {
            const bool has_run = fillable.NextRun(y, x, extent.x1, run_x0, run_x1);
            const int32_t gap_end = has_run ? run_x0 : extent.x1;
            for (int32_t gx = x; gx < gap_end; ++gx) {
                if (fillable.Get(gx - 1, y) || fillable.Get(gx + 1, y) ||
                    fillable.Get(gx, y - 1) || fillable.Get(gx, y + 1)) {
                    clear_disk(gx, y);
                }
            }
            if (!has_run) {
                break;
            }
            x = run_x1 + 1;
        }
    }
    return sealed;
}

FillMask GrowWithin(const FillMask& region, const FillMask& allowed, int32_t steps) {
    FillMask out = region;
    if (steps <= 0 || region.IsEmpty()) {
        return out;
    }
    // Frente inicial: pixels da região com vizinho (4) de fora. Basta: um pixel de fora vizinho só na
    // diagonal também é vizinho (4) de um pixel da região que já está na frente.
    std::vector<std::pair<int32_t, int32_t>> frontier;
    const RectI& box = region.SetBounds();
    for (int32_t y = box.y0; y < box.y1; ++y) {
        int32_t run_x0 = 0;
        int32_t run_x1 = 0;
        for (int32_t x = box.x0; region.NextRun(y, x, box.x1, run_x0, run_x1); x = run_x1 + 1) {
            for (int32_t rx = run_x0; rx <= run_x1; ++rx) {
                if (rx == run_x0 || rx == run_x1 || !region.Get(rx, y - 1) || !region.Get(rx, y + 1)) {
                    frontier.emplace_back(rx, y);
                }
            }
        }
    }
    std::vector<std::pair<int32_t, int32_t>> next;
    for (int32_t step = 0; step < steps && !frontier.empty(); ++step) {
        next.clear();
        for (const auto& [x, y] : frontier) {
            for (int32_t dy = -1; dy <= 1; ++dy) {
                for (int32_t dx = -1; dx <= 1; ++dx) {
                    const int32_t nx = x + dx;
                    const int32_t ny = y + dy;
                    if (allowed.Get(nx, ny) && !out.Get(nx, ny)) {
                        out.Set(nx, ny);
                        next.emplace_back(nx, ny);
                    }
                }
            }
        }
        frontier.swap(next);
    }
    return out;
}

FillMask MorphFillMask(const FillMask& mask, int32_t radius) {
    if (radius == 0 || mask.IsEmpty()) {
        return mask;
    }
    const bool grow = (radius > 0);
    const int32_t r = std::abs(radius);
    const RectI extent = mask.Extent();
    const RectI& set = mask.SetBounds();

    // Área avaliada: crescer = caixa ± r; contrair = a própria caixa. As fontes podem estar até r px
    // além dela na horizontal; na vertical, o anel cobre isso.
    const int32_t grow_px = grow ? r : 0;
    const int32_t ex0 = std::max(extent.x0, set.x0 - grow_px);
    const int32_t ex1 = std::min(extent.x1, set.x1 + grow_px);
    const int32_t ey0 = std::max(extent.y0, set.y0 - grow_px);
    const int32_t ey1 = std::min(extent.y1, set.y1 + grow_px);
    const int32_t sx0 = std::max(extent.x0, ex0 - r);
    const int32_t sx1 = std::min(extent.x1, ex1 + r);

    FillMask out(extent.x0, extent.y0, extent.x1 - extent.x0, extent.y1 - extent.y0);
    DiskProbe probe(mask, grow, r, sx0, sx1);
    for (int32_t y = ey0; y < ey1; ++y) {
        for (int32_t x = ex0; x < ex1; ++x) {
            const bool inside = mask.Get(x, y);
            if (grow && (inside || probe.Near(x, y))) {
                out.Set(x, y);
            } else if (!grow && inside && !probe.Near(x, y)) {
                out.Set(x, y);
            }
        }
    }
    return out;
}

} // namespace Draw
