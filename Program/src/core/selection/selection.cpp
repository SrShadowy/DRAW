#include "selection.hpp"
#include "../canvas/canvas.hpp"
#include <algorithm>
#include <cmath>
#include <atomic>
#include <queue>

namespace Draw {

namespace {

std::atomic<uint64_t> g_selection_revision{0};

std::vector<const Color32*> BuildWandTileTable(const Layer& layer,
                                               int32_t canvas_w,
                                               int32_t canvas_h,
                                               int32_t& out_tiles_x) {
    out_tiles_x = (canvas_w + Tile::SIZE - 1) / Tile::SIZE;
    const int32_t tiles_y = (canvas_h + Tile::SIZE - 1) / Tile::SIZE;
    std::vector<const Color32*> tile_ptrs(static_cast<size_t>(out_tiles_x) * tiles_y, nullptr);

    layer.Grid().ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& tile) {
        if (tx >= 0 && tx < out_tiles_x && ty >= 0 && ty < tiles_y) {
            tile_ptrs[static_cast<size_t>(ty) * out_tiles_x + tx] = tile.Data();
        }
    });
    return tile_ptrs;
}

Color32 SampleWandTablePixel(const std::vector<const Color32*>& tile_ptrs,
                             int32_t tiles_x,
                             int32_t x,
                             int32_t y) noexcept {
    const int32_t tx = x >> 8;
    const int32_t ty = y >> 8;
    const Color32* tdata = tile_ptrs[static_cast<size_t>(ty) * tiles_x + tx];
    if (!tdata) {
        return Color32(0, 0, 0, 0);
    }
    return tdata[((y & 255) << 8) | (x & 255)];
}

void MaterializeWandVisitedMask(const std::vector<uint8_t>& visited,
                                int32_t canvas_w,
                                const RectI& region,
                                SparseGrid& out_mask) {
    out_mask.Clear();
    for (int32_t ty = region.y0 / Tile::SIZE; ty <= region.y1 / Tile::SIZE; ++ty) {
        const int32_t tile_y0 = ty * Tile::SIZE;
        const int32_t y_start = std::max(region.y0, tile_y0);
        const int32_t y_end = std::min(region.y1, tile_y0 + Tile::SIZE - 1);

        for (int32_t tx = region.x0 / Tile::SIZE; tx <= region.x1 / Tile::SIZE; ++tx) {
            const int32_t tile_x0 = tx * Tile::SIZE;
            const int32_t x_start = std::max(region.x0, tile_x0);
            const int32_t x_end = std::min(region.x1, tile_x0 + Tile::SIZE - 1);

            bool any_visited = false;
            for (int32_t y = y_start; y <= y_end && !any_visited; ++y) {
                const uint8_t* vrow = &visited[static_cast<size_t>(y) * canvas_w + x_start];
                for (int32_t x = x_start; x <= x_end; ++x, ++vrow) {
                    if (*vrow) {
                        any_visited = true;
                        break;
                    }
                }
            }
            if (!any_visited) {
                continue;
            }

            Tile* mask_tile = out_mask.GetOrCreateTile(tx, ty);
            Color32* mdata = mask_tile->Data();
            for (int32_t y = y_start; y <= y_end; ++y) {
                const uint8_t* vrow = &visited[static_cast<size_t>(y) * canvas_w + x_start];
                Color32* mrow = &mdata[(y - tile_y0) * Tile::SIZE + (x_start - tile_x0)];
                for (int32_t x = x_start; x <= x_end; ++x, ++vrow, ++mrow) {
                    if (*vrow) {
                        *mrow = Color32(255, 255, 255, 255);
                    }
                }
            }
        }
    }
}

void FloodFillWandVisited(const std::vector<const Color32*>& tile_ptrs,
                          int32_t tiles_x,
                          int32_t w,
                          int32_t h,
                          int32_t start_x,
                          int32_t start_y,
                          int tolerance,
                          std::vector<uint8_t>& visited,
                          RectI& out_inclusive_bounds) {
    const Color32 target = SampleWandTablePixel(tile_ptrs, tiles_x, start_x, start_y);
    const int tr = target.r;
    const int tg = target.g;
    const int tb = target.b;
    const int ta = target.a;

    auto is_match = [&](int32_t x, int32_t y) noexcept -> bool {
        const Color32 c = SampleWandTablePixel(tile_ptrs, tiles_x, x, y);
        const int diff = (std::abs(static_cast<int>(c.r) - tr) +
                          std::abs(static_cast<int>(c.g) - tg) +
                          std::abs(static_cast<int>(c.b) - tb) +
                          std::abs(static_cast<int>(c.a) - ta)) / 4;
        return diff <= tolerance;
    };

    std::vector<std::pair<int32_t, int32_t>> stack;
    stack.reserve(1024);
    stack.push_back({start_x, start_y});

    int32_t rx0 = start_x;
    int32_t rx1 = start_x;
    int32_t ry0 = start_y;
    int32_t ry1 = start_y;

    while (!stack.empty()) {
        auto [cx, cy] = stack.back();
        stack.pop_back();

        if (visited[static_cast<size_t>(cy) * w + cx]) {
            continue;
        }

        int32_t lx = cx;
        while (lx > 0 && !visited[static_cast<size_t>(cy) * w + (lx - 1)] && is_match(lx - 1, cy)) {
            --lx;
        }
        int32_t rx = cx;
        while (rx + 1 < w && !visited[static_cast<size_t>(cy) * w + (rx + 1)] && is_match(rx + 1, cy)) {
            ++rx;
        }

        const size_t row_off = static_cast<size_t>(cy) * w;
        for (int32_t x = lx; x <= rx; ++x) {
            visited[row_off + x] = 1;
        }

        rx0 = std::min(rx0, lx);
        rx1 = std::max(rx1, rx);
        ry0 = std::min(ry0, cy);
        ry1 = std::max(ry1, cy);

        auto scan_row = [&](int32_t ny) {
            if (ny < 0 || ny >= h) {
                return;
            }
            const size_t noff = static_cast<size_t>(ny) * w;
            bool in_run = false;
            for (int32_t x = lx; x <= rx; ++x) {
                if (!visited[noff + x] && is_match(x, ny)) {
                    if (!in_run) {
                        stack.push_back({x, ny});
                        in_run = true;
                    }
                } else {
                    in_run = false;
                }
            }
        };

        scan_row(cy - 1);
        scan_row(cy + 1);
    }

    out_inclusive_bounds = RectI(rx0, ry0, rx1, ry1);
}

} // namespace

void Selection::Touch() noexcept {
    revision_ = g_selection_revision.fetch_add(1, std::memory_order_relaxed) + 1;
}

void Selection::Clear() noexcept {
    kind_ = SelectionKind::None;
    bounds_ = RectI();
    mask_grid_.Clear();
    Touch();
}

void Selection::SelectRect(const RectI& rect) noexcept {
    bounds_ = rect;
    if (bounds_.IsEmpty() || bounds_.Width() <= 0 || bounds_.Height() <= 0) {
        kind_ = SelectionKind::None;
        bounds_ = RectI();
    } else {
        kind_ = SelectionKind::Rect;
    }
    mask_grid_.Clear();
    Touch();
}

void Selection::SelectAll(int32_t w, int32_t h) noexcept {
    bounds_ = RectI(0, 0, w, h);
    kind_ = SelectionKind::Rect;
    mask_grid_.Clear();
    Touch();
}

void Selection::SelectMask(SparseGrid&& mask, const RectI& bounds) {
    if (bounds.IsEmpty()) {
        Clear();
        return;
    }
    mask_grid_ = std::move(mask);
    bounds_ = bounds;
    kind_ = SelectionKind::Mask;
    Touch();
}

void Selection::SelectPolygon(const std::vector<Vec2>& points, int32_t canvas_w, int32_t canvas_h) {
    if (points.size() < 3 || canvas_w <= 0 || canvas_h <= 0) {
        Clear();
        return;
    }

    mask_grid_.Clear();

    double min_py = points[0].y;
    double max_py = points[0].y;
    for (const auto& pt : points) {
        min_py = std::min(min_py, pt.y);
        max_py = std::max(max_py, pt.y);
    }

    const int32_t y0 = std::clamp(static_cast<int32_t>(std::floor(min_py)), 0, canvas_h - 1);
    const int32_t y1 = std::clamp(static_cast<int32_t>(std::ceil(max_py)), 0, canvas_h - 1);
    int32_t x0_bound = canvas_w;
    int32_t x1_bound = 0;

    std::vector<double> node_x;
    const size_t n = points.size();

    for (int32_t y = y0; y <= y1; ++y) {
        node_x.clear();
        const double cur_y = static_cast<double>(y) + 0.5;

        for (size_t i = 0, j = n - 1; i < n; j = i++) {
            const double yi = points[i].y;
            const double yj = points[j].y;
            if ((yi < cur_y && yj >= cur_y) || (yj < cur_y && yi >= cur_y)) {
                const double xi = points[i].x;
                const double xj = points[j].x;
                node_x.push_back(xi + (cur_y - yi) / (yj - yi) * (xj - xi));
            }
        }

        std::sort(node_x.begin(), node_x.end());

        for (size_t k = 0; k + 1 < node_x.size(); k += 2) {
            const int32_t sx = std::clamp(static_cast<int32_t>(std::floor(node_x[k])), 0, canvas_w - 1);
            const int32_t ex = std::clamp(static_cast<int32_t>(std::ceil(node_x[k + 1])), 0, canvas_w - 1);
            if (sx > ex) {
                continue;
            }
            x0_bound = std::min(x0_bound, sx);
            x1_bound = std::max(x1_bound, ex);

            for (int32_t x = sx; x <= ex; ++x) {
                mask_grid_.SetPixel(x, y, Color32(255, 255, 255, 255));
            }
        }
    }

    if (x0_bound <= x1_bound) {
        bounds_ = RectI(x0_bound, y0, x1_bound + 1, y1 + 1);
        kind_ = SelectionKind::Mask;
        Touch();
    } else {
        Clear();
    }
}

void Selection::SelectWand(const Canvas& canvas, int32_t start_x, int32_t start_y, int tolerance) {
    const Layer* layer = canvas.ActiveLayer();
    if (!layer || !layer->IsVisible()) {
        return;
    }

    const int32_t w = canvas.Width();
    const int32_t h = canvas.Height();
    if (w <= 0 || h <= 0 || start_x < 0 || start_x >= w || start_y < 0 || start_y >= h) {
        return;
    }

    int32_t tiles_x = 0;
    const std::vector<const Color32*> tile_ptrs = BuildWandTileTable(*layer, w, h, tiles_x);
    std::vector<uint8_t> visited(static_cast<size_t>(w) * h, 0);
    RectI region;

    FloodFillWandVisited(tile_ptrs, tiles_x, w, h, start_x, start_y, tolerance, visited, region);
    MaterializeWandVisitedMask(visited, w, region, mask_grid_);

    bounds_ = RectI(region.x0, region.y0, region.x1 + 1, region.y1 + 1);
    kind_ = SelectionKind::Mask;
    Touch();
}

void Selection::Invert(int32_t w, int32_t h) {
    if (w <= 0 || h <= 0) {
        return;
    }

    if (kind_ == SelectionKind::None) {
        SelectAll(w, h);
        return;
    }

    SparseGrid new_mask;
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            if (!IsSelected(x, y)) {
                new_mask.SetPixel(x, y, Color32(255, 255, 255, 255));
            }
        }
    }

    mask_grid_ = std::move(new_mask);
    bounds_ = RectI(0, 0, w, h);
    kind_ = SelectionKind::Mask;
    Touch();
}

void Selection::Translate(int32_t dx, int32_t dy) noexcept {
    if (kind_ == SelectionKind::None || (dx == 0 && dy == 0)) {
        return;
    }
    bounds_.x0 += dx;
    bounds_.x1 += dx;
    bounds_.y0 += dy;
    bounds_.y1 += dy;
    if (kind_ == SelectionKind::Mask) {
        mask_grid_ = mask_grid_.Translated(dx, dy);
    }
    Touch();
}

} // namespace Draw
