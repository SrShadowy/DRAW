#include "brush_wet_paint.hpp"
#include "brush_tile_stamper_math.hpp"

#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// Ladrilhos a partir dos quais a umidade é gravada em paralelo. Medido em 2026-12-11 (traço de 120
// pontos, patch de tinta, ms por carimbo, melhor de 3): com o limite do carimbo de cor (4), 200 px
// levava 0,34 contra 0,27 em série (a região paralela extra não se paga em ~4 ladrilhos); 600 px,
// 1,45 em paralelo contra 1,73 em série.
constexpr int kMinParallelWetTiles = 8;

void DepositWetPixel(Color32& cell, double rate, uint32_t now, uint32_t dry_at) {
    const uint8_t amount = RoundChannel(rate * kWetAmountMax);
    if (amount == 0) {
        return;
    }
    if (IsWetCell(cell, now)) {
        cell = MakeWetCell(std::max(cell.a, amount), std::max(WetDryAt(cell), dry_at));
    } else {
        cell = MakeWetCell(amount, dry_at);
    }
}

void DepositWetTile(const DabContext& ctx, const TileWorkItem& work, Tile& wet_tile, uint32_t now,
                    uint32_t dry_at) {
    Color32* data = wet_tile.Data();
    const bool has_selection = ctx.selection->HasSelection();
    const bool is_custom_tip = (ctx.params->custom_tip != nullptr);
    const uint8_t dab_max_amount = RoundChannel(ctx.dab_alpha * kWetAmountMax);
    for (int32_t y = work.start_y; y <= work.end_y; ++y) {
        const double dy = (static_cast<double>(y) + kHalfUnit) - ctx.pos.y;
        const double dy2 = dy * dy;
        int32_t rx_start = work.start_x;
        int32_t rx_end = work.end_x;
        if (!ComputeCircleRowSpan(ctx, work, dy2, rx_start, rx_end)) {
            continue;
        }
        Color32* row = data + static_cast<size_t>(y - work.tile_top) * Tile::SIZE;
        for (int32_t x = rx_start; x <= rx_end; ++x) {
            Color32& cell = row[x - work.tile_left];
            // Já tem o máximo que este carimbo grava (queda <= 1) e seca no mesmo traço ou depois:
            // nada muda. Os carimbos de um traço se sobrepõem ~10 vezes; isto evita a conta da
            // queda nos repetidos.
            if (cell.a >= dab_max_amount && WetDryAt(cell) >= dry_at) {
                continue;
            }
            if (has_selection && !ctx.selection->IsSelected(x, y)) {
                continue;
            }
            const double dx = (static_cast<double>(x) + kHalfUnit) - ctx.pos.x;
            double falloff = kCoverageFull;
            if (!EvaluateDabPixelFalloff(ctx, work.fully_inside, is_custom_tip, x, y, dx, dy, dy2, falloff)) {
                continue;
            }
            const double rate = ctx.dab_alpha * falloff;
            if (rate > kMinSignificantAlpha) {
                DepositWetPixel(cell, rate, now, dry_at);
            }
        }
    }
    wet_tile.MarkDirty();
}

} // namespace

void DepositWetDab(const DabContext& ctx,
                   const std::vector<TileWorkItem>& work_list,
                   SparseGrid& wet_grid,
                   uint32_t now,
                   uint32_t dry_at,
                   std::unordered_map<uint64_t, TilePtr>& old_wet_tiles) {
    // Serial: cópia para o desfazer e criação dos ladrilhos (mexem no mapa). Depois, um ladrilho
    // por item, em paralelo como o carimbo de cor (StampBatch): itens distintos, ladrilhos distintos.
    std::vector<Tile*> tiles(work_list.size(), nullptr);
    for (size_t i = 0; i < work_list.size(); ++i) {
        const TileWorkItem& work = work_list[i];
        const uint64_t key = SparseGrid::MakeKey(work.tx, work.ty);
        if (old_wet_tiles.find(key) == old_wet_tiles.end()) {
            const Tile* orig = wet_grid.GetTile(work.tx, work.ty);
            old_wet_tiles[key] = orig ? std::make_shared<Tile>(*orig) : nullptr;
        }
        tiles[i] = wet_grid.GetOrCreateTile(work.tx, work.ty);
    }
    const int total = static_cast<int>(work_list.size());
    const int workers = StampWorkerThreads(total);
    (void)workers;
#if defined(_OPENMP)
    #pragma omp parallel for schedule(guided) num_threads(workers) if(total >= kMinParallelWetTiles)
#endif
    for (int i = 0; i < total; ++i) {
        if (tiles[static_cast<size_t>(i)]) {
            DepositWetTile(ctx, work_list[static_cast<size_t>(i)], *tiles[static_cast<size_t>(i)], now, dry_at);
        }
    }
}

} // namespace Draw
