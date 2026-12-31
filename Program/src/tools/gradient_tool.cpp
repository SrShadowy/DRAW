#include "gradient_tool.hpp"
#include "write_target.hpp"
#include "../core/layers/layer_tree.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// Alfa reto: a cor do destino só conta na medida do que ainda aparece dele.
void BlendOver(Color32& dst, Color32 color, double opacity) {
    const double src_a = color.a / kChannelMax * opacity;
    const double under_a = dst.a / kChannelMax * (1.0 - src_a);
    const double out_a = src_a + under_a;
    if (out_a <= 0) {
        return;
    }
    const auto mix = [&](uint8_t src, uint8_t under) {
        return static_cast<uint8_t>((src * src_a + under * under_a) / out_a + kHalfUnit);
    };
    dst = Color32(mix(color.r, dst.r), mix(color.g, dst.g), mix(color.b, dst.b),
                  static_cast<uint8_t>(out_a * kChannelMax + kHalfUnit));
}

void FillGradientTile(Tile& tile, const Selection& sel, bool lock_alpha,
                      int32_t tile_left, int32_t tile_top,
                      int32_t start_x, int32_t end_x, int32_t start_y, int32_t end_y,
                      Vec2 start, double dx, double dy, double len_sq, double radius,
                      const GradientRamp& ramp, bool translucent, bool is_mask, GradientType type) {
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

            const auto [color, opacity] = SampleGradient(ramp, t);
            const uint8_t cr = color.r;
            const uint8_t cg = color.g;
            const uint8_t cb = color.b;
            const uint8_t ca = color.a;

            Color32& dst = tile_data[row_off + (x - tile_left)];
            if (translucent && is_mask) {
                dst.a = static_cast<uint8_t>(ca * opacity + dst.a * (1.0 - opacity) + kHalfUnit);
            } else if (translucent && !lock_alpha) {
                BlendOver(dst, color, opacity);
            } else if (lock_alpha) {
                double src_a = ca / 255.0 * opacity * (dst.a / 255.0);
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
    return Apply(canvas, start, end, GradientRamp{{0, start_color, 1}, {1, end_color, 1}}, type, out_old_tiles);
}

RectI GradientTool::Apply(Canvas& canvas, Vec2 start, Vec2 end, GradientRamp ramp, GradientType type,
                          std::unordered_map<uint64_t, TilePtr>* out_old_tiles) {
    Layer* layer = canvas.ActiveLayer();
    if (!layer || !layer->IsVisible() || IsLayerLocked(canvas, *layer) || !layer->TakesPaint()) {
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
    bool translucent = false;
    for (ResolvedGradientStop& stop : ramp) {
        stop.color = target.Ink(stop.color);
        translucent = translucent || stop.opacity < 1;
    }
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
                    (*out_old_tiles)[k] = grid.SnapshotTile(k);
                }
            }

            Tile* tile = grid.GetOrCreateTile(tx, ty);
            FillGradientTile(*tile, sel, lock_alpha, tile_left, tile_top,
                             start_x, end_x, start_y, end_y,
                             start, dx, dy, len_sq, radius, ramp, translucent, target.is_mask, type);
        }
    }
    if (target.is_mask || translucent) {   // a ponta transparente não deixa ladrilhos vazios
        grid.PruneEmptyTiles();
    }

    return apply_bounds;
}

} // namespace Draw
