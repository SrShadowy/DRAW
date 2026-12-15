#include "brush_engine.hpp"
#include "brush_ink_dynamics.hpp"
#include "brush_tile_stamper_color_blend.hpp"
#include "brush_tile_stamper_math.hpp"
#include <algorithm>
#include <cmath>

// Contorno do traço: a borda é uma tinta própria, estampada ANTES da cor do pincel e recortada
// pela cobertura do traço até aqui. Assim o contorno envolve a união dos carimbos, sem aparecer
// dentro do traço quando os carimbos se sobrepõem. A cobertura é por traço (I8: mesmo replay,
// desfazer e coop), não da camada inteira.

namespace Draw {

namespace {

// Cobertura do carimbo na grade do traço: o mesmo formato da ponta (inclui textura e ponta
// personalizada), em alfa de 8 bits. Um ladrilho é resolvido antes do laço de pixel (I5).
void MarkCoverageTile(SparseGrid& coverage, const DabContext& ctx, const TileWorkItem& work) {
    Tile* tile = coverage.GetOrCreateTile(work.tx, work.ty);
    Color32* data = tile->Data();
    const bool custom_tip = ctx.params->custom_tip != nullptr;
    const size_t row_stride = static_cast<size_t>(Tile::SIZE);

    for (int32_t y = work.start_y; y <= work.end_y; ++y) {
        const double dy = (static_cast<double>(y) + kHalfUnit) - ctx.pos.y;
        const double dy2 = dy * dy;
        int32_t x0 = work.start_x;
        int32_t x1 = work.end_x;
        if (!ComputeCircleRowSpan(ctx, work, dy2, x0, x1)) {
            continue;
        }
        Color32* row = data + static_cast<size_t>(y - work.tile_top) * row_stride;
        for (int32_t x = x0; x <= x1; ++x) {
            const double dx = (static_cast<double>(x) + kHalfUnit) - ctx.pos.x;
            double falloff = kCoverageFull;
            if (!EvaluateDabPixelFalloff(ctx, work.fully_inside, custom_tip, x, y, dx, dy, dy2, falloff)) {
                continue;
            }
            Color32& cell = row[static_cast<size_t>(x - work.tile_left)];
            const uint8_t alpha = RoundChannel(falloff * kChannelMax);
            if (alpha > cell.a) {
                cell.a = alpha;
            }
        }
    }
}

// Um ladrilho da borda. `radius` é o limite da tinta; a cobertura vem da grade do traço.
[[nodiscard]] bool StampBorderTile(const BorderEffect& border, const DabContext& border_ctx,
                                   const TileWorkItem& work, const SparseGrid& coverage,
                                   double radius) {
    const Color32* cover_data = nullptr;
    const Tile* cover_tile = coverage.GetTile(work.tx, work.ty);
    if (cover_tile) {
        cover_data = cover_tile->Data();
    }
    Color32* tile_data = work.tile->Data();
    const bool has_selection = border_ctx.selection && border_ctx.selection->HasSelection();
    bool modified = false;

    for (int32_t y = work.start_y; y <= work.end_y; ++y) {
        const double dy = (static_cast<double>(y) + kHalfUnit) - border_ctx.pos.y;
        const double dy2 = dy * dy;
        if (dy2 > border_ctx.r_outer2) {
            continue;
        }
        const uint32_t row_seed = DitherRowSeed(y, border_ctx.dab_index);
        const size_t row_offset = static_cast<size_t>(y - work.tile_top) * Tile::SIZE;
        const size_t cover_offset = static_cast<size_t>(y - work.tile_top) * Tile::SIZE;

        for (int32_t x = work.start_x; x <= work.end_x; ++x) {
            const double dx = (static_cast<double>(x) + kHalfUnit) - border_ctx.pos.x;
            const double dist2 = dx * dx + dy2;
            if (dist2 > border_ctx.r_outer2) {
                continue;
            }
            if (has_selection && !border_ctx.selection->IsSelected(x, y)) {
                continue;
            }
            const double alpha = border_ctx.dab_alpha * border.AlphaAt(std::sqrt(dist2) - radius);
            if (alpha <= kMinSignificantAlpha) {
                continue;
            }
            const size_t index = static_cast<size_t>(x - work.tile_left);
            const double covered = cover_data ? kAlphaUnit[cover_data[cover_offset + index].a] : 0;
            const double visible = alpha * (kCoverageFull - covered);
            if (visible <= kMinSignificantAlpha) {
                continue;
            }
            Color32& dst = tile_data[row_offset + index];
            if (BlendColorPixel(border_ctx, dst, visible, DabDitherUnitWithRowSeed(x, row_seed))) {
                modified = true;
            }
        }
    }
    if (modified) {
        work.tile->MarkDirty();
    }
    return modified;
}

} // namespace

void BrushEngine::StampBorder(Canvas& canvas, const DabContext& ctx,
                              const std::vector<TileWorkItem>& paint_work,
                              std::vector<std::pair<int32_t, int32_t>>& out_tiles, RectI& out_bounds) {
    out_tiles.clear();
    out_bounds = RectI();
    if (!UsesBorder(params_, params_.mode)) {
        return;
    }
    Layer* layer = ResolveTargetLayer(canvas);
    if (!layer) {
        return;
    }
    SparseGrid& grid = TargetGrid(*layer);

    // A cobertura do carimbo atual entra ANTES da borda: o contorno sai só debaixo/fora da tinta.
    for (const TileWorkItem& work : paint_work) {
        MarkCoverageTile(stroke_border_coverage_, ctx, work);
    }

    const double outer_r = ctx.r_outer + params_.border.WidthPx();
    const int32_t min_x = std::max<int32_t>(0, static_cast<int32_t>(std::floor(ctx.pos.x - outer_r)));
    const int32_t max_x = std::min<int32_t>(canvas.Width() - 1,
                                            static_cast<int32_t>(std::ceil(ctx.pos.x + outer_r)));
    const int32_t min_y = std::max<int32_t>(0, static_cast<int32_t>(std::floor(ctx.pos.y - outer_r)));
    const int32_t max_y = std::min<int32_t>(canvas.Height() - 1,
                                            static_cast<int32_t>(std::ceil(ctx.pos.y + outer_r)));
    if (min_x > max_x || min_y > max_y) {
        return;
    }
    const RectI bounds(min_x, min_y, max_x, max_y);

    border_work_list_.clear();
    CollectDabTileWorkItems(params_, grid, ctx.pos, outer_r * outer_r, /*r_inner=*/0, bounds,
                            stroke_old_tiles_, border_work_list_, /*deposits_nothing=*/false);

    DabContext border_ctx = ctx;
    border_ctx.r_outer = outer_r;
    border_ctx.r_outer2 = outer_r * outer_r;
    border_ctx.r_inner2 = 0;
    border_ctx.fade_range = std::max(kMinSignificantAlpha, params_.border.WidthPx());
    border_ctx.dab_alpha = params_.border.Opacity() * (params_.border.Color().a / kChannelMax);
    border_ctx.active_color = params_.border.Color();
    border_ctx.picked_ink_color = params_.border.Color();
    border_ctx.ink_r = params_.border.Color().r;
    border_ctx.ink_g = params_.border.Color().g;
    border_ctx.ink_b = params_.border.Color().b;
    border_ctx.mask_hide_target = kNotPaintingMask;
    border_ctx.smudge_accum = nullptr;
    border_ctx.smudge_mix = nullptr;

    for (TileWorkItem& work : border_work_list_) {
        if (StampBorderTile(params_.border, border_ctx, work, stroke_border_coverage_, ctx.radius)) {
            out_tiles.emplace_back(work.tx, work.ty);
        }
    }
    out_bounds = bounds;
}

} // namespace Draw
