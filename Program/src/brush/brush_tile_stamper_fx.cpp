#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_math.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr int kBlurNeighborCount = 5;
constexpr int kBlurCenterNeighborIndex = 4;
constexpr double kBlurCenterWeight = 2.0;
constexpr double kBlurWeightSum = 6.0;
constexpr double kBlurRateScale = 0.45;
constexpr double kBlurAlphaRateScale = 0.5;

bool ApplyBlurPixel(const DabContext& ctx,
                    const Color32* tile_data,
                    const Color32* top_p,
                    const Color32* bot_p,
                    const Color32* lft_p,
                    const Color32* rgt_p,
                    int32_t x,
                    int32_t y,
                    int32_t lx,
                    int32_t ly,
                    size_t row_offset,
                    double falloff,
                    Color32& dst) noexcept {
    const Color32 old_dst = dst;

    const Color32 n_top = (ly > 0)
        ? tile_data[row_offset - Tile::SIZE + lx]
        : ((y > 0 && top_p) ? top_p[(Tile::SIZE - 1) * Tile::SIZE + lx] : dst);
    const Color32 n_bot = (ly < Tile::SIZE - 1)
        ? tile_data[row_offset + Tile::SIZE + lx]
        : ((y < ctx.canvas_height - 1 && bot_p) ? bot_p[lx] : dst);
    const Color32 n_lft = (lx > 0)
        ? tile_data[row_offset + lx - 1]
        : ((x > 0 && lft_p) ? lft_p[row_offset + (Tile::SIZE - 1)] : dst);
    const Color32 n_rgt = (lx < Tile::SIZE - 1)
        ? tile_data[row_offset + lx + 1]
        : ((x < ctx.canvas_width - 1 && rgt_p) ? rgt_p[row_offset] : dst);

    const Color32 nbrs[kBlurNeighborCount] = {n_top, n_bot, n_lft, n_rgt, dst};

    double tot_r = 0.0;
    double tot_g = 0.0;
    double tot_b = 0.0;
    double col_w = 0.0;
    double tot_a = 0.0;
    for (int n = 0; n < kBlurNeighborCount; ++n) {
        const double w = (n == kBlurCenterNeighborIndex) ? kBlurCenterWeight : 1.0;
        tot_a += nbrs[n].a * w;
        if (nbrs[n].a > 0) {
            const double eff_w = w * (static_cast<double>(nbrs[n].a) / kChannelMax);
            tot_r += nbrs[n].r * eff_w;
            tot_g += nbrs[n].g * eff_w;
            tot_b += nbrs[n].b * eff_w;
            col_w += eff_w;
        }
    }

    if (col_w <= kMinSignificantAlpha) {
        return false;
    }

    const double avg_r = tot_r / col_w;
    const double avg_g = tot_g / col_w;
    const double avg_b = tot_b / col_w;
    const double blur_rate = ctx.dab_alpha * falloff * kBlurRateScale;
    const double dither_u = DabDitherUnit(x, y, ctx.dab_index);

    dst.r = QuantizeChannel(dst.r + (avg_r - dst.r) * blur_rate, dither_u);
    dst.g = QuantizeChannel(dst.g + (avg_g - dst.g) * blur_rate, dither_u);
    dst.b = QuantizeChannel(dst.b + (avg_b - dst.b) * blur_rate, dither_u);
    if (!ctx.lock_alpha) {
        const double avg_a = tot_a / kBlurWeightSum;
        dst.a = QuantizeChannel(dst.a + (avg_a - dst.a) * (blur_rate * kBlurAlphaRateScale), dither_u);
    }
    return dst != old_dst;
}

// Deposita a tinta do patch em `dst` com taxa `rate`, em espaco pre-multiplicado e INCLUINDO alfa:
// tinta transparente apaga gradualmente (degrade), tinta opaca cria cobertura no vazio.
bool ApplySmudgePixel(const DabContext& ctx,
                      int32_t x,
                      int32_t y,
                      double rate,
                      const SmudgeInk& ink,
                      Color32& dst) noexcept {
    constexpr double kChannelMax = 255.0;
    const Color32 old_dst = dst;
    const double dither_u = DabDitherUnit(x, y, ctx.dab_index);

    if (ctx.lock_alpha) {
        if (dst.a == 0 || ink.a <= 0.0f) {
            return false;
        }
        // Alfa travado: so a cor muda, ponderada pela quantidade de tinta no patch.
        const double t = rate * ink.a / kChannelMax;
        const double inv_a = kChannelMax / ink.a;
        dst.r = QuantizeChannel(dst.r + (ink.r * inv_a - dst.r) * t, dither_u);
        dst.g = QuantizeChannel(dst.g + (ink.g * inv_a - dst.g) * t, dither_u);
        dst.b = QuantizeChannel(dst.b + (ink.b * inv_a - dst.b) * t, dither_u);
        return dst != old_dst;
    }

    const double da = dst.a / kChannelMax;
    const double new_a = dst.a + (ink.a - dst.a) * rate;
    const double new_r = dst.r * da + (ink.r - dst.r * da) * rate;
    const double new_g = dst.g * da + (ink.g - dst.g * da) * rate;
    const double new_b = dst.b * da + (ink.b - dst.b * da) * rate;
    const uint8_t out_a = QuantizeChannel(new_a, dither_u);
    if (out_a == 0) {
        dst = Color32::Transparent();
        return dst != old_dst;
    }
    const double unpremul = kChannelMax / new_a;
    dst.r = QuantizeChannel(new_r * unpremul, dither_u);
    dst.g = QuantizeChannel(new_g * unpremul, dither_u);
    dst.b = QuantizeChannel(new_b * unpremul, dither_u);
    dst.a = out_a;
    return dst != old_dst;
}

} // namespace

bool BrushTileStamper::StampTile_Blur(const DabContext& ctx, TileWorkItem& work) {
    Color32* tile_data = work.tile->Data();
    bool modified = false;

    const bool has_selection = ctx.selection->HasSelection();
    const bool is_custom_tip = (ctx.params->custom_tip != nullptr);

    const Tile* t_top = (work.ty > 0) ? ctx.grid->GetTile(work.tx, work.ty - 1) : nullptr;
    const Tile* t_bot = ctx.grid->GetTile(work.tx, work.ty + 1);
    const Tile* t_lft = (work.tx > 0) ? ctx.grid->GetTile(work.tx - 1, work.ty) : nullptr;
    const Tile* t_rgt = ctx.grid->GetTile(work.tx + 1, work.ty);
    const Color32* top_p = t_top ? t_top->Data() : nullptr;
    const Color32* bot_p = t_bot ? t_bot->Data() : nullptr;
    const Color32* lft_p = t_lft ? t_lft->Data() : nullptr;
    const Color32* rgt_p = t_rgt ? t_rgt->Data() : nullptr;

    for (int32_t y = work.start_y; y <= work.end_y; ++y) {
        const double dy = (static_cast<double>(y) + 0.5) - ctx.pos.y;
        const double dy2 = dy * dy;
        int32_t rx_start = work.start_x;
        int32_t rx_end = work.end_x;
        if (!ComputeCircleRowSpan(ctx, work, dy2, rx_start, rx_end)) {
            continue;
        }

        const int32_t ly = y - work.tile_top;
        const size_t row_offset = static_cast<size_t>(ly) * Tile::SIZE;
        for (int32_t x = rx_start; x <= rx_end; ++x) {
            if (has_selection && !ctx.selection->IsSelected(x, y)) {
                continue;
            }
            const double dx = (static_cast<double>(x) + 0.5) - ctx.pos.x;
            double falloff = 1.0;
            if (!EvaluateDabPixelFalloff(ctx, work.fully_inside, is_custom_tip, x, y, dx, dy, dy2, falloff)) {
                continue;
            }

            const int32_t lx = x - work.tile_left;
            Color32& dst = tile_data[row_offset + lx];
            if (dst.a == 0) {
                continue;
            }
            if (ApplyBlurPixel(ctx, tile_data, top_p, bot_p, lft_p, rgt_p,
                               x, y, lx, ly, row_offset, falloff, dst)) {
                modified = true;
            }
        }
    }

    if (modified) {
        work.tile->MarkDirty();
    }
    return modified;
}

bool BrushTileStamper::StampTile_Smudge(const DabContext& ctx, TileWorkItem& work) {
    if (!ctx.smudge_accum || !ctx.smudge_accum->IsReady()) {
        return false;
    }

    const int32_t patch_x0 = ctx.smudge_accum->X0();
    const int32_t patch_x1 = patch_x0 + ctx.smudge_accum->Size() - 1;
    const int32_t patch_y0 = ctx.smudge_accum->Y0();
    const int32_t patch_y1 = patch_y0 + ctx.smudge_accum->Size() - 1;

    const int32_t y_begin = std::max(work.start_y, patch_y0);
    const int32_t y_end = std::min(work.end_y, patch_y1);
    if (y_begin > y_end || work.end_x < patch_x0 || work.start_x > patch_x1) {
        return false;
    }

    Color32* tile_data = work.tile->Data();
    bool modified = false;
    const bool has_selection = ctx.selection->HasSelection();
    const bool is_custom_tip = (ctx.params->custom_tip != nullptr);
    const bool coarse = ctx.smudge_accum->Step() > 1;

    for (int32_t y = y_begin; y <= y_end; ++y) {
        const double dy = (static_cast<double>(y) + 0.5) - ctx.pos.y;
        const double dy2 = dy * dy;
        int32_t rx_start = work.start_x;
        int32_t rx_end = work.end_x;
        if (!ComputeCircleRowSpan(ctx, work, dy2, rx_start, rx_end)) {
            continue;
        }
        rx_start = std::max(rx_start, patch_x0);
        rx_end = std::min(rx_end, patch_x1);
        if (rx_start > rx_end) {
            continue;
        }

        const SmudgeInk* ink_row = coarse ? nullptr : ctx.smudge_accum->RowData(y);
        if (!coarse && !ink_row) {
            continue;
        }
        const BilinearRow brow = coarse ? ctx.smudge_accum->SampleRow(y) : BilinearRow{};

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
            const double rate = ctx.dab_alpha * falloff;
            if (rate <= kMinSignificantAlpha) {
                continue;
            }
            Color32& dst = tile_data[row_offset + (x - work.tile_left)];
            const SmudgeInk ink = coarse ? ctx.smudge_accum->SampleWithRow(x, brow) : ink_row[x - patch_x0];
            if (ApplySmudgePixel(ctx, x, y, rate, ink, dst)) {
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
