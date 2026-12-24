#include "brush_ink_dynamics.hpp"
#include "color_mix.hpp"
#include "brush_tile_stamper_math.hpp"
#include <utility>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr double kColorBlendFreshReduction = 0.7;
constexpr double kEmptyTipRechargeDecay = 0.25;

// Ponta = média de cor ativa (o resto do peso), tela e tinta que já estava na ponta, no espaço de
// mistura do pincel.
void MixTipInk(ColorMixMode mode, Color32 canvas_color, double canvas_weight, double tip_weight,
               double total_weight, InkState& ink) {
    const Color32 tip(RoundChannel(ink.r), RoundChannel(ink.g), RoundChannel(ink.b), ink.active_color.a);
    const MixVector active = EncodeMix(mode, ink.active_color);
    const MixVector under = EncodeMix(mode, canvas_color);
    const MixVector held = EncodeMix(mode, tip);
    const float w_under = static_cast<float>(canvas_weight / total_weight);
    const float w_held = static_cast<float>(tip_weight / total_weight);
    MixVector mixed{};
    for (int i = 0; i < kMixBands; ++i) {
        mixed[i] = active[i] + (under[i] - active[i]) * w_under + (held[i] - active[i]) * w_held;
    }
    std::array<double, 3> rgb{};
    DecodeMix(mode, mixed, rgb);
    ink.r = rgb[0];
    ink.g = rgb[1];
    ink.b = rgb[2];
}

} // namespace

void InitializeStrokeInk(const Canvas& /*canvas*/,
                         const Layer* layer,
                         const BrushParams& params,
                         Vec2 start_pos,
                         InkState& ink,
                         const WetPickup& wet) {
    ink.picked_ink_color = ink.active_color;
    ink.r = static_cast<double>(ink.active_color.r);
    ink.g = static_cast<double>(ink.active_color.g);
    ink.b = static_cast<double>(ink.active_color.b);

    if (!layer) {
        return;
    }

    const Color32 canvas_col = layer->Grid().GetPixel(
        static_cast<int32_t>(start_pos.x),
        static_cast<int32_t>(start_pos.y));

    if (params.mode == BrushPaintMode::Smudge) {
        if (canvas_col.a > 0) {
            ink.r = canvas_col.r;
            ink.g = canvas_col.g;
            ink.b = canvas_col.b;
            ink.picked_ink_color = canvas_col;
        } else {
            ink.picked_ink_color = Color32::Transparent();
        }
        return;
    }

    const bool is_wet_mode =
        (params.mode == BrushPaintMode::Brush || params.mode == BrushPaintMode::WaterColor);
    if (!is_wet_mode || canvas_col.a == 0) {
        return;
    }

    const double c_r = canvas_col.r;
    const double c_g = canvas_col.g;
    const double c_b = canvas_col.b;
    const double sa = static_cast<double>(canvas_col.a) / kChannelMax;

    const double w_fresh = (1.0 - params.dilution) * (1.0 - params.color_blending * kColorBlendFreshReduction);
    const double w_canvas = params.color_blending * sa *
        wet.FactorAt(static_cast<int32_t>(start_pos.x), static_cast<int32_t>(start_pos.y));
    const double total_weight = w_fresh + w_canvas;
    if (total_weight > kMinSignificantAlpha) {
        const double ar = static_cast<double>(ink.active_color.r);
        const double ag = static_cast<double>(ink.active_color.g);
        const double ab = static_cast<double>(ink.active_color.b);
        if (params.mix_mode != ColorMixMode::Regular) {
            MixTipInk(params.mix_mode, canvas_col, w_canvas, 0.0, total_weight, ink);
        } else {
            ink.r = std::clamp(ar + ((c_r - ar) * w_canvas) / total_weight, 0.0, kChannelMax);
            ink.g = std::clamp(ag + ((c_g - ag) * w_canvas) / total_weight, 0.0, kChannelMax);
            ink.b = std::clamp(ab + ((c_b - ab) * w_canvas) / total_weight, 0.0, kChannelMax);
        }
        ink.picked_ink_color = Color32(
            RoundChannel(ink.r), RoundChannel(ink.g), RoundChannel(ink.b), ink.active_color.a);
    }
}

void UpdateDabInkDynamics(const Canvas& /*canvas*/,
                          const SparseGrid& grid,
                          const BrushParams& params,
                          Vec2 dab_pos,
                          InkState& ink,
                          double& in_out_dab_alpha,
                          bool allow_dry,
                          const WetPickup& wet_pickup,
                          const Color32* sampled_override) {
    const bool wet = params.mode == BrushPaintMode::WaterColor || params.mode == BrushPaintMode::Brush;
    if (!wet && !(allow_dry && params.carry_ink)) {
        return;
    }

    const double ar = static_cast<double>(ink.active_color.r);
    const double ag = static_cast<double>(ink.active_color.g);
    const double ab = static_cast<double>(ink.active_color.b);

    const Color32 sampled = sampled_override
        ? *sampled_override
        : grid.GetPixel(static_cast<int32_t>(dab_pos.x), static_cast<int32_t>(dab_pos.y));

    if (sampled.a > 0) {
        const double c_r = sampled.r;
        const double c_g = sampled.g;
        const double c_b = sampled.b;
        const double sa = static_cast<double>(sampled.a) / kChannelMax;

        const double w_fresh = (1.0 - params.dilution) * (1.0 - params.color_blending * kColorBlendFreshReduction);
        const double w_canvas = params.color_blending * sa *
            wet_pickup.FactorAt(static_cast<int32_t>(dab_pos.x), static_cast<int32_t>(dab_pos.y));
        const double w_tip = params.persistence * (1.0 - std::min(w_canvas, 1.0));
        const double total_weight = w_fresh + w_canvas + w_tip;
        if (total_weight > kMinSignificantAlpha && params.mix_mode != ColorMixMode::Regular) {
            MixTipInk(params.mix_mode, sampled, w_canvas, w_tip, total_weight, ink);
        } else if (total_weight > kMinSignificantAlpha) {
            ink.r = std::clamp(ar + ((c_r - ar) * w_canvas + (ink.r - ar) * w_tip) / total_weight, 0.0, kChannelMax);
            ink.g = std::clamp(ag + ((c_g - ag) * w_canvas + (ink.g - ag) * w_tip) / total_weight, 0.0, kChannelMax);
            ink.b = std::clamp(ab + ((c_b - ab) * w_canvas + (ink.b - ab) * w_tip) / total_weight, 0.0, kChannelMax);
        }
    } else {
        // Em área transparente da camada, a ponta recarrega gradualmente até a cor ativa exata
        const double retain = 1.0 - (1.0 - params.persistence) * kEmptyTipRechargeDecay;
        ink.r = std::clamp(ar + (ink.r - ar) * retain, 0.0, kChannelMax);
        ink.g = std::clamp(ag + (ink.g - ag) * retain, 0.0, kChannelMax);
        ink.b = std::clamp(ab + (ink.b - ab) * retain, 0.0, kChannelMax);
    }

    ink.picked_ink_color = Color32(
        RoundChannel(ink.r), RoundChannel(ink.g), RoundChannel(ink.b), ink.active_color.a);

    if (params.mode == BrushPaintMode::WaterColor) {
        in_out_dab_alpha *= (1.0 - params.dilution * kWaterColorDilutionAlphaScale);
    }
}

namespace {

// Carimbo que alcança muitos ladrilhos (pincel gigante): copiar o ladrilho de antes para o desfazer
// e alocar os que ainda não existem custa 256 KB cada um, e feito um a um numa thread só chegava a
// um sexto do tempo do carimbo. A partir deste tanto de ladrilhos o trabalho de memória fica para
// depois do laço e é repartido entre threads; abaixo disso segue tudo na hora, como sempre.
constexpr size_t kDeferredTileMemoryMinTiles = 64;
constexpr int kMaxTileMemoryThreads = 12;
// Donos de um ladrilho só da grade, com o ponteiro que a coleta segura: a grade e ela.
constexpr long kOwnersOfPrivateTile = 2;

// Um ladrilho cujo trabalho de memória ficou para depois: guardar `orig` (o estado de antes do
// traço) e/ou alocar o ladrilho novo. `item_index` é a posição do item em out_work_list.
struct DeferredTileMemory {
    size_t item_index = 0;
    uint64_t key = 0;
    const Tile* orig = nullptr;
    bool needs_snapshot = false;
    // Preenchido na coleta quando `orig` já é dividido (com o histórico): ele mesmo é o retrato, e a
    // cópia vai para a grade. Senão a cópia é o retrato, e a escrita vai no lugar.
    TilePtr snapshot;
    TilePtr created;
};

// Faz as cópias e as alocações em paralelo e entrega tudo aos mapas em série (os mapas não são de
// várias threads). O resultado é o mesmo do caminho imediato: a cópia é tirada antes de qualquer
// carimbo, e ladrilho novo nasce zerado.
void ResolveDeferredTileMemory(std::vector<DeferredTileMemory>& deferred, SparseGrid& grid,
                               std::unordered_map<uint64_t, TilePtr>& stroke_old_tiles,
                               std::vector<TileWorkItem>& work_list) {
    const int count = static_cast<int>(deferred.size());
#if defined(_OPENMP)
    #pragma omp parallel for schedule(static) num_threads(std::min(count, kMaxTileMemoryThreads))
#endif
    for (int i = 0; i < count; ++i) {
        DeferredTileMemory& job = deferred[static_cast<size_t>(i)];
        if (!job.orig) {
            job.created = std::make_shared<Tile>();
        } else if (job.snapshot) {
            job.created = std::make_shared<Tile>(*job.orig);
        } else {
            job.snapshot = std::make_shared<Tile>(*job.orig);
        }
    }
    for (DeferredTileMemory& job : deferred) {
        if (job.needs_snapshot) {
            stroke_old_tiles[job.key] = std::move(job.snapshot);
        }
        if (job.created) {
            TileWorkItem& item = work_list[job.item_index];
            item.tile = grid.SetTile(item.tx, item.ty, std::move(job.created));
        }
    }
}

} // namespace

namespace {

// O carimbo deste modo não tem como mudar um ladrilho vazio em (tx, ty)?
template <typename IsEmpty>
[[nodiscard]] bool StampCannotChangeEmptyTile(const BrushParams& params, const IsEmpty& is_empty,
                                              int32_t tx, int32_t ty, bool deposits_nothing) {
    switch (params.mode) {
        case BrushPaintMode::Eraser:
            return true;
        case BrushPaintMode::Smudge:
            return deposits_nothing;
        case BrushPaintMode::Blur:
            // O desfoque pula pixel transparente, mas o vizinho com conteúdo lê este ladrilho na
            // borda: existindo (vazio) ele vale transparente; faltando, o vizinho repete a própria
            // cor. Só sai de cena quando não há vizinho com conteúdo para lê-lo.
            return is_empty(tx - 1, ty) && is_empty(tx + 1, ty) && is_empty(tx, ty - 1) && is_empty(tx, ty + 1);
        default:
            return false;
    }
}

} // namespace

void CollectDabTileWorkItems(const BrushParams& params,
                             SparseGrid& grid,
                             Vec2 dab_pos,
                             double r_outer2,
                             double r_inner2,
                             const RectI& pixel_bounds,
                             std::unordered_map<uint64_t, TilePtr>& stroke_old_tiles,
                             std::vector<TileWorkItem>& out_work_list,
                             bool deposits_nothing,
                             bool tiles_behind) {
    const int32_t min_tx = pixel_bounds.x0 / Tile::SIZE;
    const int32_t max_tx = pixel_bounds.x1 / Tile::SIZE;
    const int32_t min_ty = pixel_bounds.y0 / Tile::SIZE;
    const int32_t max_ty = pixel_bounds.y1 / Tile::SIZE;

    const size_t candidate_tiles = static_cast<size_t>(max_ty - min_ty + 1) * (max_tx - min_tx + 1);
    out_work_list.reserve(candidate_tiles);
    const bool defer_memory = candidate_tiles >= kDeferredTileMemoryMinTiles;
    std::vector<DeferredTileMemory> deferred;
    const auto is_empty = [&](int32_t tx, int32_t ty) {
        if (tiles_behind && stroke_old_tiles.contains(SparseGrid::MakeKey(tx, ty))) {
            return false;
        }
        const Tile* tile = std::as_const(grid).GetTile(tx, ty);
        return tile == nullptr || tile->IsCompletelyTransparent();
    };

    for (int32_t ty = min_ty; ty <= max_ty; ++ty) {
        const int32_t tile_top = ty * Tile::SIZE;
        const int32_t start_y = std::max(pixel_bounds.y0, tile_top);
        const int32_t end_y = std::min(pixel_bounds.y1, tile_top + Tile::SIZE - 1);

        for (int32_t tx = min_tx; tx <= max_tx; ++tx) {
            const int32_t tile_left = tx * Tile::SIZE;
            const int32_t start_x = std::max(pixel_bounds.x0, tile_left);
            const int32_t end_x = std::min(pixel_bounds.x1, tile_left + Tile::SIZE - 1);

            const double cx = std::clamp(dab_pos.x, static_cast<double>(start_x) + 0.5, static_cast<double>(end_x) + 0.5);
            const double cy = std::clamp(dab_pos.y, static_cast<double>(start_y) + 0.5, static_cast<double>(end_y) + 0.5);
            if ((dab_pos.x - cx) * (dab_pos.x - cx) + (dab_pos.y - cy) * (dab_pos.y - cy) > r_outer2) {
                continue;
            }

            const uint64_t k = SparseGrid::MakeKey(tx, ty);
            const Tile* orig = std::as_const(grid).GetTile(tx, ty);
            // Uma consulta por ladrilho: num ladrilho alocado e vazio ela lê os 256 KB.
            const bool was_empty = is_empty(tx, ty);
            if (was_empty && StampCannotChangeEmptyTile(params, is_empty, tx, ty, deposits_nothing)) {
                continue;
            }
            const bool needs_snapshot = stroke_old_tiles.find(k) == stroke_old_tiles.end();
            Tile* tile = nullptr;
            if (defer_memory && (needs_snapshot || !orig)) {
                DeferredTileMemory job;
                job.item_index = out_work_list.size();
                job.key = k;
                job.orig = orig;
                job.needs_snapshot = needs_snapshot;
                TilePtr shared = grid.SharedTile(k);
                if (shared.use_count() > kOwnersOfPrivateTile) {
                    job.snapshot = std::move(shared);   // o da grade entra em ResolveDeferredTileMemory
                } else {
                    tile = shared.get();   // só desta grade (ou nulo: o novo também entra lá)
                }
                deferred.push_back(std::move(job));
            } else {
                if (needs_snapshot) {
                    stroke_old_tiles[k] = grid.SnapshotTile(k);
                }
                tile = grid.GetOrCreateTile(tx, ty);
            }

            bool fully_inside = false;
            if (!params.custom_tip && r_inner2 > 0.0) {
                const double sx = static_cast<double>(start_x) + 0.5 - dab_pos.x;
                const double ex = static_cast<double>(end_x) + 0.5 - dab_pos.x;
                const double sy = static_cast<double>(start_y) + 0.5 - dab_pos.y;
                const double ey = static_cast<double>(end_y) + 0.5 - dab_pos.y;
                fully_inside = (sx * sx + sy * sy <= r_inner2 &&
                                ex * ex + sy * sy <= r_inner2 &&
                                sx * sx + ey * ey <= r_inner2 &&
                                ex * ex + ey * ey <= r_inner2);
            }

            const bool is_full_tile = (start_x == tile_left && end_x == tile_left + Tile::SIZE - 1 &&
                                       start_y == tile_top && end_y == tile_top + Tile::SIZE - 1);

            TileWorkItem item;
            item.tile = tile;
            item.tx = tx;
            item.ty = ty;
            item.start_x = start_x;
            item.end_x = end_x;
            item.start_y = start_y;
            item.end_y = end_y;
            item.tile_left = tile_left;
            item.tile_top = tile_top;
            item.fully_inside = fully_inside;
            item.is_full_tile = is_full_tile;
            item.was_empty = was_empty;
            out_work_list.push_back(item);
        }
    }
    if (!deferred.empty()) {
        ResolveDeferredTileMemory(deferred, grid, stroke_old_tiles, out_work_list);
    }
}

namespace {

// Parte do carimbo que cai no ladrilho, em pixels do canvas (x1/y1 exclusivos). `dab_bounds` tem os
// extremos inclusivos, como sai de ComputeClampedDabBounds; nenhum carimbo escreve fora dele.
RectI DabRectInTile(const RectI& dab_bounds, int32_t tile_left, int32_t tile_top) noexcept {
    return RectI(std::max(dab_bounds.x0, tile_left),
                 std::max(dab_bounds.y0, tile_top),
                 std::min(dab_bounds.x1 + 1, tile_left + Tile::SIZE),
                 std::min(dab_bounds.y1 + 1, tile_top + Tile::SIZE));
}

} // namespace

void AccumulateDirtyTiles(const std::vector<std::pair<int32_t, int32_t>>& modified_tiles,
                          const RectI& dab_bounds,
                          std::vector<std::pair<int32_t, int32_t>>& last_dirty_tiles,
                          std::vector<RectI>& last_dirty_tile_rects,
                          RectI& last_dirty_rect) {
    if (modified_tiles.empty()) {
        return;
    }
    const bool was_empty = last_dirty_tiles.empty();
    if (was_empty) {
        last_dirty_tiles.reserve(modified_tiles.size());
        last_dirty_tile_rects.reserve(modified_tiles.size());
    }
    for (const auto& tpos : modified_tiles) {
        const int32_t tile_left = tpos.first * Tile::SIZE;
        const int32_t tile_top = tpos.second * Tile::SIZE;
        const RectI dab_rect = DabRectInTile(dab_bounds, tile_left, tile_top);
        const auto known = was_empty
            ? last_dirty_tiles.end()
            : std::find(last_dirty_tiles.begin(), last_dirty_tiles.end(), tpos);
        if (known == last_dirty_tiles.end()) {
            last_dirty_tiles.push_back(tpos);
            last_dirty_tile_rects.push_back(dab_rect);
        } else {
            RectI& rect = last_dirty_tile_rects[static_cast<size_t>(known - last_dirty_tiles.begin())];
            rect.ExpandToInclude(dab_rect.x0, dab_rect.y0);
            rect.ExpandToInclude(dab_rect.x1 - 1, dab_rect.y1 - 1);
        }
        // Sem trecho conhecido dentro do ladrilho, vale o ladrilho inteiro.
        const RectI touched = dab_rect.IsEmpty()
            ? RectI(tile_left, tile_top, tile_left + Tile::SIZE, tile_top + Tile::SIZE)
            : dab_rect;
        last_dirty_rect.ExpandToInclude(touched.x0, touched.y0);
        last_dirty_rect.ExpandToInclude(touched.x1 - 1, touched.y1 - 1);
    }
}

} // namespace Draw
