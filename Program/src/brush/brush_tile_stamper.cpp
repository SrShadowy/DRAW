#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_math.hpp"
#include "brush_tile_stamper_blend_cache.hpp"
#include "brush_tile_stamper_color_blend.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <thread>
#if defined(_OPENMP)
#include <omp.h>
#endif

namespace Draw {

namespace {

constexpr int kMinParallelWorkerThreads = 2;
constexpr int kMaxSmallBatchWorkerThreads = 12;
constexpr int kMaxLargeBatchWorkerThreads = 24;
constexpr int kLargeBatchTileThreshold = 32;
constexpr double kLutMinRadius = 64.0;

bool StampFullInteriorColor(const DabContext& ctx, TileWorkItem& work, Color32* tile_data) {
    bool modified = false;
    if (ctx.dab_alpha >= kOpaqueAlphaThreshold) {
        for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
            if (tile_data[i] != ctx.picked_ink_color) {
                tile_data[i] = ctx.picked_ink_color;
                modified = true;
            }
        }
        if (modified) {
            work.tile->MarkDirty();
        }
        return modified;
    }

    if (work.was_empty) {
        Color32 col = ctx.picked_ink_color;
        col.a = RoundChannel(ctx.dab_alpha * kChannelMax);
        if (col.a > 0) {
            std::fill_n(tile_data, Tile::PIXEL_COUNT, col);
            work.tile->MarkDirty();
            return true;
        }
        return false;
    }

    modified = StampFullInteriorBlended(ctx, work, tile_data);
    if (modified) {
        work.tile->MarkDirty();
    }
    return modified;
}

void BuildRadialFalloffLut(DabContext& ctx, DabFalloffLut& lut) noexcept {
    const double inv_k = 1.0 / static_cast<double>(DabContext::kLutSize);
    for (int i = 0; i <= DabContext::kLutSize; ++i) {
        const double dist2 = (static_cast<double>(i) * inv_k) * ctx.r_outer2;
        if (dist2 <= ctx.r_inner2) {
            lut[i] = 1.0f;
        } else {
            const double dist = std::sqrt(dist2);
            const double f = (ctx.r_outer - dist) / ctx.fade_range;
            lut[i] = static_cast<float>(std::clamp(f, 0.0, 1.0));
        }
    }
    ctx.falloff_lut = lut.data();
    ctx.lut_scale = static_cast<double>(DabContext::kLutSize) / ctx.r_outer2;
}

std::vector<std::pair<int32_t, int32_t>> StampSequentialBatch(
    const DabContext& local_ctx,
    std::vector<TileWorkItem>& work_list) {
    std::vector<std::pair<int32_t, int32_t>> modified_tiles;
    modified_tiles.reserve(work_list.size());
    for (auto& work : work_list) {
        if (BrushTileStamper::StampTile_Blur(local_ctx, work)) {
            modified_tiles.push_back({work.tx, work.ty});
        }
    }
    return modified_tiles;
}

// Pincel com mistura perceptual/pigmento (o dedo com mistura é o smudge_mix, decidido no motor).
[[nodiscard]] bool UsesInkMixStamp(const BrushParams& params) noexcept {
    return params.mix_mode != ColorMixMode::Regular && params.mode != BrushPaintMode::Smudge &&
           SupportsColorMix(params.mode);
}

} // namespace

int StampWorkerThreads(int total_tiles) noexcept {
    static const int max_hw_threads = []() {
        const unsigned int hw = std::thread::hardware_concurrency();
        return (hw > 1) ? static_cast<int>(hw - 1) : 1;
    }();
    const int cap = (total_tiles >= kLargeBatchTileThreshold)
        ? kMaxLargeBatchWorkerThreads
        : kMaxSmallBatchWorkerThreads;
    return std::clamp(std::min(max_hw_threads, total_tiles), kMinParallelWorkerThreads, cap);
}

bool WantsDabFalloffLut(const DabContext& ctx) noexcept {
    return ctx.params->custom_tip == nullptr && ctx.radius > kLutMinRadius && ctx.r_outer2 > 0.0;
}

void PrepareDabFalloffLut(DabContext& ctx, DabFalloffLut& lut) noexcept {
    if (WantsDabFalloffLut(ctx)) {
        BuildRadialFalloffLut(ctx, lut);
    }
}

bool BrushTileStamper::CanStampOrdered(const BrushParams& params) noexcept {
    return params.mode != BrushPaintMode::Blur && params.mode != BrushPaintMode::Smudge &&
           !UsesInkMixStamp(params);
}

bool BrushTileStamper::StampTileByMode(const DabContext& local_ctx, TileWorkItem& work) {
    if (PaintsMaskValue(local_ctx)) {
        return BrushTileStamper::StampTile_MaskValue(local_ctx, work);
    }
    // Normal segue nos carimbos originais (golden byte a byte). Os carimbos de mistura não passam
    // aqui: o StampBatch os desvia antes para o StampMixBatch.
    switch (local_ctx.params->mode) {
        case BrushPaintMode::BinaryPen:
            return BrushTileStamper::StampTile_BinaryPen(local_ctx, work);
        case BrushPaintMode::Eraser:
            return BrushTileStamper::StampTile_Eraser(local_ctx, work);
        case BrushPaintMode::Marker:
            return BrushTileStamper::StampTile_Marker(local_ctx, work);
        case BrushPaintMode::Smudge:
            return BrushTileStamper::StampTile_Smudge(local_ctx, work);
        default:
            return BrushTileStamper::StampTile_Color(local_ctx, work);
    }
}

bool BrushTileStamper::StampTile_Color(const DabContext& ctx, TileWorkItem& work) {
    Color32* tile_data = work.tile->Data();
    const bool has_selection = ctx.selection->HasSelection();
    const bool has_texture = (ctx.params->texture != nullptr);

    // Atalho do tile inteiro: só sem textura (F19), que varia por pixel.
    if (work.fully_inside && work.is_full_tile && !has_selection && !ctx.lock_alpha && !has_texture) {
        return StampFullInteriorColor(ctx, work, tile_data);
    }

    bool modified = false;
    const bool is_custom_tip = (ctx.params->custom_tip != nullptr);

    if (!has_selection && !has_texture && !is_custom_tip) {
        if (work.fully_inside) {
            const double src_a = ctx.dab_alpha;
            if (src_a > kMinSignificantAlpha) {
                std::optional<ConstantAlphaBlender> blender;
                if (WorthConstantAlphaBlender(work)) {
                    blender.emplace(ctx, src_a, ConstantAlphaFormula::Span);
                }
                for (int32_t y = work.start_y; y <= work.end_y; ++y) {
                    const uint32_t row_seed = DitherRowSeed(y, ctx.dab_index);
                    Color32* row = tile_data + static_cast<size_t>(y - work.tile_top) * Tile::SIZE;
                    for (int32_t x = work.start_x; x <= work.end_x; ++x) {
                        Color32& dst = row[x - work.tile_left];
                        const bool changed = blender
                            ? blender->Blend(dst, x, row_seed)
                            : BlendColorPixel(ctx, dst, src_a, DabDitherUnitWithRowSeed(x, row_seed));
                        modified = changed || modified;
                    }
                }
            }
        } else {
            // Pixels com cobertura total (ainda dentro do miolo) têm o alfa do carimbo: a mistura
            // deles sai da tabela por cor. Só é montada se o ladrilho tiver algum e a área compensar.
            const bool caches_full_coverage = WorthConstantAlphaBlender(work);
            std::optional<ConstantAlphaBlender> full_coverage;
            for (int32_t y = work.start_y; y <= work.end_y; ++y) {
                const double dy = (static_cast<double>(y) + kHalfUnit) - ctx.pos.y;
                const double dy2 = dy * dy;
                int32_t rx_start = work.start_x;
                int32_t rx_end = work.end_x;
                if (!ComputeCircleRowSpan(ctx, work, dy2, rx_start, rx_end)) {
                    continue;
                }

                const uint32_t row_seed = DitherRowSeed(y, ctx.dab_index);
                Color32* row = tile_data + static_cast<size_t>(y - work.tile_top) * Tile::SIZE;
                for (int32_t x = rx_start; x <= rx_end; ++x) {
                    const double dx = (static_cast<double>(x) + kHalfUnit) - ctx.pos.x;
                    double falloff = kCoverageFull;
                    if (!GetFalloff(ctx, dx, dy2, falloff)) {
                        continue;
                    }
                    const double src_a = ctx.dab_alpha * falloff;
                    if (src_a <= kMinSignificantAlpha) {
                        continue;
                    }
                    Color32& dst = row[x - work.tile_left];
                    if (caches_full_coverage && falloff == kCoverageFull) {
                        if (!full_coverage) {
                            full_coverage.emplace(ctx, src_a, ConstantAlphaFormula::Span);
                        }
                        modified = full_coverage->Blend(dst, x, row_seed) || modified;
                    } else if (BlendColorPixel(ctx, dst, src_a, DabDitherUnitWithRowSeed(x, row_seed))) {
                        modified = true;
                    }
                }
            }
        }

        if (modified) {
            work.tile->MarkDirty();
        }
        return modified;
    }

    for (int32_t y = work.start_y; y <= work.end_y; ++y) {
        const double dy = (static_cast<double>(y) + kHalfUnit) - ctx.pos.y;
        const double dy2 = dy * dy;
        int32_t rx_start = work.start_x;
        int32_t rx_end = work.end_x;
        if (!ComputeCircleRowSpan(ctx, work, dy2, rx_start, rx_end)) {
            continue;
        }

        const uint32_t row_seed = DitherRowSeed(y, ctx.dab_index);
        const size_t row_offset = static_cast<size_t>(y - work.tile_top) * Tile::SIZE;
        for (int32_t x = rx_start; x <= rx_end; ++x) {
            if (has_selection && !ctx.selection->IsSelected(x, y)) {
                continue;
            }
            const double dx = (static_cast<double>(x) + kHalfUnit) - ctx.pos.x;
            double falloff = kCoverageFull;
            if (!EvaluateDabPixelFalloff(ctx, work.fully_inside, is_custom_tip, x, y, dx, dy, dy2, falloff)) {
                continue;
            }

            const double src_a = ctx.dab_alpha * falloff;
            if (src_a <= kMinSignificantAlpha) {
                continue;
            }

            Color32& dst = tile_data[row_offset + (x - work.tile_left)];
            if (BlendColorPixel(ctx, dst, src_a, DabDitherUnitWithRowSeed(x, row_seed))) {
                modified = true;
            }
        }
    }

    if (modified) {
        work.tile->MarkDirty();
    }
    return modified;
}

std::vector<std::pair<int32_t, int32_t>> BrushTileStamper::StampBatch(
    const DabContext& ctx,
    std::vector<TileWorkItem>& work_list) {
    std::vector<std::pair<int32_t, int32_t>> modified_tiles;
    if (work_list.empty()) {
        return modified_tiles;
    }

    DabContext local_ctx = ctx;
    DabFalloffLut lut;
    PrepareDabFalloffLut(local_ctx, lut);

    if (local_ctx.params->mode == BrushPaintMode::Blur) {
        return StampSequentialBatch(local_ctx, work_list);
    }

    // Carimbos de mistura dividem o lote em faixas de linhas (StampMixBatch), não em tiles. O patch
    // de tinta (dedo ou F21f) tem prioridade: ele já carrega as cores e ignora a cor fixa por carimbo.
    // Na máscara (F25) só o valor da cor conta: não há mistura de tinta.
    const bool mixes_ink = !PaintsMaskValue(local_ctx);
    if (mixes_ink && local_ctx.smudge_mix != nullptr) {
        return BrushTileStamper::StampMixBatch(local_ctx, work_list, false);
    }
    if (mixes_ink && UsesInkMixStamp(*local_ctx.params)) {
        return BrushTileStamper::StampMixBatch(local_ctx, work_list, true);
    }

    const int total = static_cast<int>(work_list.size());
    const int workers = StampWorkerThreads(total);
    std::vector<uint8_t> modified_flags(static_cast<size_t>(total), 0);

#if defined(_OPENMP)
    #pragma omp parallel for schedule(guided) num_threads(workers) \
        if(total >= kMinParallelWorkTiles)
#endif
    for (int i = 0; i < total; ++i) {
        modified_flags[i] = StampTileByMode(local_ctx, work_list[i]) ? 1 : 0;
    }

    modified_tiles.reserve(static_cast<size_t>(total));
    for (int i = 0; i < total; ++i) {
        if (modified_flags[i]) {
            modified_tiles.push_back({work_list[i].tx, work_list[i].ty});
        }
    }
    return modified_tiles;
}

} // namespace Draw
