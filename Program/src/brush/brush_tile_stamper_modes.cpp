#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_math.hpp"

namespace Draw {

namespace {

bool FillBinaryPenFullTile(Color32* tile_data, Color32 active_color) noexcept {
    bool modified = false;
    for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
        if (tile_data[i] != active_color) {
            tile_data[i] = active_color;
            modified = true;
        }
    }
    return modified;
}

bool ApplyErasePixel(const DabContext& ctx,
                     Color32& dst,
                     int32_t x,
                     int32_t y,
                     double falloff) noexcept {
    if (dst.a == 0) {
        return false;
    }

    const double erase_amount = ctx.dab_alpha * falloff;
    const double new_a = static_cast<double>(dst.a) * (1.0 - erase_amount);
    const uint8_t target_a = QuantizeChannel(new_a, DabDitherUnit(x, y, ctx.dab_index));
    if (dst.a == target_a) {
        return false;
    }

    if (target_a == 0) {
        dst = Color32::Transparent();
    } else {
        dst.a = target_a;
    }
    return true;
}

bool ApplyMarkerPixel(const DabContext& ctx,
                      Color32& dst,
                      int32_t x,
                      int32_t y,
                      double falloff) noexcept {
    const double marker_a = ctx.dab_alpha * falloff * kMarkerAlphaScale;
    const Color32 old_dst = dst;
    const double dither_u = DabDitherUnit(x, y, ctx.dab_index);

    if (dst.a == 0) {
        if (!ctx.lock_alpha) {
            dst.r = ctx.active_color.r;
            dst.g = ctx.active_color.g;
            dst.b = ctx.active_color.b;
            dst.a = QuantizeChannel(marker_a * kChannelMax, dither_u);
        }
        return dst != old_dst;
    }

    dst.r = QuantizeChannel(
        dst.r + (static_cast<double>(ctx.active_color.r) - dst.r) * marker_a, dither_u);
    dst.g = QuantizeChannel(
        dst.g + (static_cast<double>(ctx.active_color.g) - dst.g) * marker_a, dither_u);
    dst.b = QuantizeChannel(
        dst.b + (static_cast<double>(ctx.active_color.b) - dst.b) * marker_a, dither_u);

    if (!ctx.lock_alpha) {
        const double max_a = ctx.params->density * kChannelMax;
        if (static_cast<double>(dst.a) < max_a) {
            const double target_a = dst.a + marker_a * (max_a - dst.a);
            dst.a = QuantizeChannel(target_a, dither_u);
        }
    }
    return dst != old_dst;
}

} // namespace

bool BrushTileStamper::StampTile_BinaryPen(const DabContext& ctx, TileWorkItem& work) {
    Color32* tile_data = work.tile->Data();
    if (work.fully_inside && work.is_full_tile && !ctx.selection->HasSelection() && !ctx.params->texture) {
        const bool modified = FillBinaryPenFullTile(tile_data, ctx.active_color);
        if (modified) {
            work.tile->MarkDirty();
        }
        return modified;
    }

    bool modified = false;
    const bool has_selection = ctx.selection->HasSelection();
    const bool is_custom_tip = (ctx.params->custom_tip != nullptr);

    for (int32_t y = work.start_y; y <= work.end_y; ++y) {
        const double dy = (static_cast<double>(y) + 0.5) - ctx.pos.y;
        const double dy2 = dy * dy;
        int32_t rx_start = work.start_x;
        int32_t rx_end = work.end_x;
        if (!ComputeCircleRowSpan(ctx, work, dy2, rx_start, rx_end)) {
            continue;
        }

        const size_t row_offset = static_cast<size_t>(y - work.tile_top) * Tile::SIZE;
        for (int32_t x = rx_start; x <= rx_end; ++x) {
            if (has_selection && !ctx.selection->IsSelected(x, y)) {
                continue;
            }
            const double dx = (static_cast<double>(x) + 0.5) - ctx.pos.x;
            double falloff = 1.0;
            if (!EvaluateDabPixelFalloff(ctx, work.fully_inside, is_custom_tip, x, y, dx, dy, dy2, falloff)) {
                continue;
            }
            Color32& dst = tile_data[row_offset + (x - work.tile_left)];
            if (dst != ctx.active_color) {
                dst = ctx.active_color;
                modified = true;
            }
        }
    }

    if (modified) {
        work.tile->MarkDirty();
    }
    return modified;
}

bool BrushTileStamper::StampTile_Eraser(const DabContext& ctx, TileWorkItem& work) {
    Color32* tile_data = work.tile->Data();
    bool modified = false;
    const bool has_selection = ctx.selection->HasSelection();
    const bool is_custom_tip = (ctx.params->custom_tip != nullptr);

    for (int32_t y = work.start_y; y <= work.end_y; ++y) {
        const double dy = (static_cast<double>(y) + 0.5) - ctx.pos.y;
        const double dy2 = dy * dy;
        int32_t rx_start = work.start_x;
        int32_t rx_end = work.end_x;
        if (!ComputeCircleRowSpan(ctx, work, dy2, rx_start, rx_end)) {
            continue;
        }

        const size_t row_offset = static_cast<size_t>(y - work.tile_top) * Tile::SIZE;
        for (int32_t x = rx_start; x <= rx_end; ++x) {
            if (has_selection && !ctx.selection->IsSelected(x, y)) {
                continue;
            }
            const double dx = (static_cast<double>(x) + 0.5) - ctx.pos.x;
            double falloff = 1.0;
            if (!EvaluateDabPixelFalloff(ctx, work.fully_inside, is_custom_tip, x, y, dx, dy, dy2, falloff)) {
                continue;
            }

            Color32& dst = tile_data[row_offset + (x - work.tile_left)];
            if (ApplyErasePixel(ctx, dst, x, y, falloff)) {
                modified = true;
            }
        }
    }

    if (modified) {
        work.tile->MarkDirty();
    }
    return modified;
}

bool BrushTileStamper::StampTile_Marker(const DabContext& ctx, TileWorkItem& work) {
    Color32* tile_data = work.tile->Data();
    bool modified = false;
    const bool has_selection = ctx.selection->HasSelection();
    const bool is_custom_tip = (ctx.params->custom_tip != nullptr);

    for (int32_t y = work.start_y; y <= work.end_y; ++y) {
        const double dy = (static_cast<double>(y) + 0.5) - ctx.pos.y;
        const double dy2 = dy * dy;
        int32_t rx_start = work.start_x;
        int32_t rx_end = work.end_x;
        if (!ComputeCircleRowSpan(ctx, work, dy2, rx_start, rx_end)) {
            continue;
        }

        const size_t row_offset = static_cast<size_t>(y - work.tile_top) * Tile::SIZE;
        for (int32_t x = rx_start; x <= rx_end; ++x) {
            if (has_selection && !ctx.selection->IsSelected(x, y)) {
                continue;
            }
            const double dx = (static_cast<double>(x) + 0.5) - ctx.pos.x;
            double falloff = 1.0;
            if (!EvaluateDabPixelFalloff(ctx, work.fully_inside, is_custom_tip, x, y, dx, dy, dy2, falloff)) {
                continue;
            }

            Color32& dst = tile_data[row_offset + (x - work.tile_left)];
            if (ApplyMarkerPixel(ctx, dst, x, y, falloff)) {
                modified = true;
            }
        }
    }

    if (modified) {
        work.tile->MarkDirty();
    }
    return modified;
}

} // namespace Draw
