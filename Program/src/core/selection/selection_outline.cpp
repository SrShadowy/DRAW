#include "selection_outline.hpp"
#include <algorithm>
#include <unordered_map>

namespace Draw {

namespace {

constexpr int32_t kNoRun = -1;

int32_t FloorDivTile(int32_t v) noexcept {
    return (v >= 0) ? (v / Tile::SIZE) : -((-v + Tile::SIZE - 1) / Tile::SIZE);
}

// row[k] recebe a cobertura do pixel x = bounds.x0 - 1 + k; as pontas (k = 0 e k = width + 1)
// ficam sempre vazias para fechar o contorno nas bordas de Bounds().
void SampleMaskRow(const Selection& sel, int32_t y, std::vector<uint8_t>& row) {
    std::fill(row.begin(), row.end(), 0);
    const RectI& b = sel.Bounds();
    const int32_t ty = FloorDivTile(y);
    const int32_t local_y = y - ty * Tile::SIZE;

    for (int32_t tx = FloorDivTile(b.x0); tx <= FloorDivTile(b.x1 - 1); ++tx) {
        const Tile* tile = sel.MaskGrid().GetTile(tx, ty);
        if (!tile) {
            continue;
        }
        const int32_t tile_left = tx * Tile::SIZE;
        const int32_t x_start = std::max(b.x0, tile_left);
        const int32_t x_end = std::min(b.x1, tile_left + Tile::SIZE);
        const Color32* src = tile->Data() + static_cast<size_t>(local_y) * Tile::SIZE;
        for (int32_t x = x_start; x < x_end; ++x) {
            row[static_cast<size_t>(x - b.x0 + 1)] = (src[x - tile_left].a > 0) ? 1 : 0;
        }
    }
}

void AppendRectOutline(const RectI& b, std::vector<OutlineSegment>& out) {
    out.push_back({b.x0, b.y0, b.x1, b.y0});
    out.push_back({b.x1, b.y0, b.x1, b.y1});
    out.push_back({b.x0, b.y1, b.x1, b.y1});
    out.push_back({b.x0, b.y0, b.x0, b.y1});
}

} // namespace

std::vector<OutlineSegment> BuildSelectionOutline(const Selection& sel) {
    std::vector<OutlineSegment> out;
    const RectI& b = sel.Bounds();
    if (!sel.HasSelection() || b.IsEmpty()) {
        return out;
    }
    if (sel.Kind() == SelectionKind::Rect) {
        AppendRectOutline(b, out);
        return out;
    }

    const int32_t width = b.Width();
    std::vector<uint8_t> prev(static_cast<size_t>(width) + 2, 0);
    std::vector<uint8_t> cur(static_cast<size_t>(width) + 2, 0);
    std::vector<int32_t> open_since(static_cast<size_t>(width) + 1, kNoRun);

    for (int32_t y = b.y0; y <= b.y1; ++y) {
        const bool inside = (y < b.y1);
        if (inside) {
            SampleMaskRow(sel, y, cur);
        } else {
            std::fill(cur.begin(), cur.end(), 0);
        }

        // Bordas horizontais na linha y (entre a linha de pixels y-1 e y)
        int32_t run_start = kNoRun;
        for (int32_t k = 1; k <= width + 1; ++k) {
            const bool edge = (k <= width) && (prev[k] != cur[k]);
            if (edge && run_start == kNoRun) {
                run_start = k;
            } else if (!edge && run_start != kNoRun) {
                out.push_back({b.x0 + run_start - 1, y, b.x0 + k - 1, y});
                run_start = kNoRun;
            }
        }

        // Bordas verticais em x = b.x0 + i, unidas entre linhas consecutivas
        for (int32_t i = 0; i <= width; ++i) {
            const bool edge = inside && (cur[i] != cur[i + 1]);
            int32_t& since = open_since[static_cast<size_t>(i)];
            if (edge && since == kNoRun) {
                since = y;
            } else if (!edge && since != kNoRun) {
                out.push_back({b.x0 + i, since, b.x0 + i, y});
                since = kNoRun;
            }
        }

        std::swap(prev, cur);
    }
    return out;
}

std::vector<std::vector<OutlinePoint>> BuildSelectionContours(const Selection& sel) {
    const std::vector<OutlineSegment> segs = BuildSelectionOutline(sel);
    std::vector<std::vector<OutlinePoint>> contours;
    if (segs.empty()) {
        return contours;
    }

    auto key_of = [](int32_t x, int32_t y) noexcept {
        return SparseGrid::MakeKey(x, y);
    };
    std::unordered_multimap<uint64_t, size_t> by_endpoint;
    by_endpoint.reserve(segs.size() * 2);
    for (size_t i = 0; i < segs.size(); ++i) {
        by_endpoint.emplace(key_of(segs[i].x0, segs[i].y0), i);
        by_endpoint.emplace(key_of(segs[i].x1, segs[i].y1), i);
    }

    std::vector<uint8_t> used(segs.size(), 0);
    for (size_t start = 0; start < segs.size(); ++start) {
        if (used[start]) {
            continue;
        }
        used[start] = 1;
        std::vector<OutlinePoint> contour;
        contour.push_back({segs[start].x0, segs[start].y0});
        OutlinePoint tip{segs[start].x1, segs[start].y1};
        contour.push_back(tip);

        bool extended = true;
        while (extended) {
            extended = false;
            const auto [first, last] = by_endpoint.equal_range(key_of(tip.x, tip.y));
            for (auto it = first; it != last; ++it) {
                const size_t idx = it->second;
                if (used[idx]) {
                    continue;
                }
                used[idx] = 1;
                const OutlineSegment& s = segs[idx];
                const bool from_start = (s.x0 == tip.x && s.y0 == tip.y);
                tip = from_start ? OutlinePoint{s.x1, s.y1} : OutlinePoint{s.x0, s.y0};
                contour.push_back(tip);
                extended = true;
                break;
            }
        }
        contours.push_back(std::move(contour));
    }
    return contours;
}

} // namespace Draw
