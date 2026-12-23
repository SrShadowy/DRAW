#include "gradient_tool.hpp"
#include "write_target.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

void FillGradientTile(Tile& tile, const Selection& sel, bool lock_alpha,
                      int32_t tile_left, int32_t tile_top,
                      int32_t start_x, int32_t end_x, int32_t start_y, int32_t end_y,
                      Vec2 start, double dx, double dy, double len_sq, double radius,
                      Color32 start_color, Color32 end_color, GradientType type) {
    Color32* tile_data = tile.Data();
    for (int32_t y = start_y; y <= end_y; ++y) {
        size_t row_off = static_cast<size_t>(y - tile_top) * Tile::SIZE;
        for (int32_t x = start_x; x <= end_x; ++x) {
            if (!sel.IsSelected(x, y)) {
                continue;
            }

            double t = 0.0;
            if (type == GradientType::Linear) {
                t = ((x - start.x) * dx + (y - start.y) * dy) / len_sq;
            } else {
                double dist = std::sqrt((x - start.x) * (x - start.x) + (y - start.y) * (y - start.y));
                t = dist / radius;
            }
            t = std::clamp(t, 0.0, 1.0);

            double inv_t = 1.0 - t;
            uint8_t cr = static_cast<uint8_t>(start_color.r * inv_t + end_color.r * t);
            uint8_t cg = static_cast<uint8_t>(start_color.g * inv_t + end_color.g * t);
            uint8_t cb = static_cast<uint8_t>(start_color.b * inv_t + end_color.b * t);
            uint8_t ca = static_cast<uint8_t>(start_color.a * inv_t + end_color.a * t);

            Color32& dst = tile_data[row_off + (x - tile_left)];
            if (lock_alpha) {
                double src_a = ca / 255.0 * (dst.a / 255.0);
                double inv_a = 1.0 - src_a;
                dst.r = static_cast<uint8_t>(cr * src_a + dst.r * inv_a);
                dst.g = static_cast<uint8_t>(cg * src_a + dst.g * inv_a);
                dst.b = static_cast<uint8_t>(cb * src_a + dst.b * inv_a);
            } else {
                dst = Color32(cr, cg, cb, ca);
            }
        }
    }
    tile.MarkDirty();
}

} // namespace

RectI GradientTool::Apply(Canvas& canvas, Vec2 start, Vec2 end,
                          Color32 start_color, Color32 end_color,
                          GradientType type,
                          std::unordered_map<uint64_t, TilePtr>* out_old_tiles) {
    Layer* layer = canvas.ActiveLayer();
    if (!layer || !layer->IsVisible() || layer->IsLocked() || layer->IsLinework()) {
        return RectI();
    }

    int32_t w = canvas.Width();
    int32_t h = canvas.Height();
    if (w <= 0 || h <= 0) {
        return RectI();
    }

    double dx = end.x - start.x;
    double dy = end.y - start.y;
    double len_sq = dx * dx + dy * dy;
    if (len_sq < 1.0) {
        len_sq = 1.0;
    }
    double radius = std::sqrt(len_sq);

    const WriteTarget target = WriteTarget::Of(*layer);
    SparseGrid& grid = target.grid;
    const bool lock_alpha = target.lock_alpha;
    start_color = target.Ink(start_color);
    end_color = target.Ink(end_color);
    const Selection& sel = canvas.GetSelection();

    RectI apply_bounds(0, 0, w, h);
    if (sel.HasSelection()) {
        apply_bounds = sel.Bounds();
        apply_bounds.x0 = std::clamp(apply_bounds.x0, 0, w);
        apply_bounds.y0 = std::clamp(apply_bounds.y0, 0, h);
        apply_bounds.x1 = std::clamp(apply_bounds.x1, 0, w);
        apply_bounds.y1 = std::clamp(apply_bounds.y1, 0, h);
        if (apply_bounds.IsEmpty()) {
            return RectI();
        }
    }

    int32_t min_tx = apply_bounds.x0 / Tile::SIZE;
    int32_t max_tx = std::min((w - 1) / Tile::SIZE, (apply_bounds.x1 - 1) / Tile::SIZE);
    int32_t min_ty = apply_bounds.y0 / Tile::SIZE;
    int32_t max_ty = std::min((h - 1) / Tile::SIZE, (apply_bounds.y1 - 1) / Tile::SIZE);

    for (int32_t ty = min_ty; ty <= max_ty; ++ty) {
        int32_t tile_top = ty * Tile::SIZE;
        int32_t start_y = std::max(apply_bounds.y0, tile_top);
        int32_t end_y = std::min(apply_bounds.y1 - 1, tile_top + Tile::SIZE - 1);

        for (int32_t tx = min_tx; tx <= max_tx; ++tx) {
            int32_t tile_left = tx * Tile::SIZE;
            int32_t start_x = std::max(apply_bounds.x0, tile_left);
            int32_t end_x = std::min(apply_bounds.x1 - 1, tile_left + Tile::SIZE - 1);

            if (out_old_tiles) {
                uint64_t k = SparseGrid::MakeKey(tx, ty);
                if (out_old_tiles->find(k) == out_old_tiles->end()) {
                    Tile* orig = grid.GetTile(tx, ty);
                    (*out_old_tiles)[k] = orig ? std::make_shared<Tile>(*orig) : nullptr;
                }
            }

            Tile* tile = grid.GetOrCreateTile(tx, ty);
            FillGradientTile(*tile, sel, lock_alpha, tile_left, tile_top,
                             start_x, end_x, start_y, end_y,
                             start, dx, dy, len_sq, radius, start_color, end_color, type);
        }
    }
    if (target.is_mask) {
        grid.PruneEmptyTiles();
    }

    return apply_bounds;
}

} // namespace Draw
