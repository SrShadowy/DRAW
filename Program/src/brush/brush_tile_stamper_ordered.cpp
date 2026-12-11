#include "brush_tile_stamper.hpp"

#include <algorithm>
#include <memory>
#include <unordered_map>
#if defined(_OPENMP)
#include <omp.h>
#endif

// F21g — carimbos ordenados de um passo (cerdas). Cada ladrilho é de uma thread só e recebe os
// carimbos na ordem do vetor: o pixel passa pela mesma sequência do carimbo-a-carimbo. Arquivo
// separado de brush_tile_stamper.cpp (teto G5).

namespace Draw {

namespace {

// Um ladrilho e os carimbos (índice do carimbo, índice do item) que caem nele, em ordem.
struct OrderedTileUnit {
    std::vector<std::pair<int, int>> entries;
};

std::vector<OrderedTileUnit> GroupByTile(const std::vector<std::vector<TileWorkItem>>& work_lists) {
    std::vector<OrderedTileUnit> units;
    std::unordered_map<uint64_t, size_t> unit_of_tile;
    for (size_t d = 0; d < work_lists.size(); ++d) {
        for (size_t i = 0; i < work_lists[d].size(); ++i) {
            const TileWorkItem& item = work_lists[d][i];
            const uint64_t key = SparseGrid::MakeKey(item.tx, item.ty);
            auto [it, inserted] = unit_of_tile.try_emplace(key, units.size());
            if (inserted) {
                units.emplace_back();
            }
            units[it->second].entries.push_back({static_cast<int>(d), static_cast<int>(i)});
        }
    }
    return units;
}

} // namespace

std::vector<std::vector<std::pair<int32_t, int32_t>>> BrushTileStamper::StampOrderedBatch(
    std::vector<DabContext>& ctxs, std::vector<std::vector<TileWorkItem>>& work_lists) {
    // Tabelas só para quem usa (32 KB cada), sem zerar: cada uma é preenchida inteira.
    const auto wanted = static_cast<size_t>(std::count_if(ctxs.begin(), ctxs.end(), WantsDabFalloffLut));
    const std::unique_ptr<DabFalloffLut[]> luts = std::make_unique_for_overwrite<DabFalloffLut[]>(wanted);
    std::vector<std::vector<uint8_t>> modified(work_lists.size());
    size_t next_lut = 0;
    for (size_t d = 0; d < ctxs.size(); ++d) {
        if (WantsDabFalloffLut(ctxs[d])) {
            PrepareDabFalloffLut(ctxs[d], luts[next_lut++]);
        }
        modified[d].assign(work_lists[d].size(), 0);
    }

    const std::vector<OrderedTileUnit> units = GroupByTile(work_lists);
    const int total = static_cast<int>(units.size());
    const int workers = StampWorkerThreads(total);

#if defined(_OPENMP)
    #pragma omp parallel for schedule(dynamic, 1) num_threads(workers) if(total >= kMinParallelWorkTiles)
#endif
    for (int u = 0; u < total; ++u) {
        const std::vector<std::pair<int, int>>& entries = units[static_cast<size_t>(u)].entries;
        for (size_t k = 0; k < entries.size(); ++k) {
            const auto [d, i] = entries[k];
            TileWorkItem& item = work_lists[static_cast<size_t>(d)][static_cast<size_t>(i)];
            const bool eraser = ctxs[static_cast<size_t>(d)].params->mode == BrushPaintMode::Eraser;
            if (k > 0 && (item.is_full_tile || eraser)) {
                // Um carimbo anterior deste passo já escreveu aqui: o "estava vazio" é o de agora,
                // como no carimbo-a-carimbo (o atalho do ladrilho inteiro depende dele, e a
                // borracha pula ladrilho vazio, como o CollectDabTileWorkItems).
                item.was_empty = item.tile->IsCompletelyTransparent();
                if (eraser && item.was_empty) {
                    continue;
                }
            }
            modified[static_cast<size_t>(d)][static_cast<size_t>(i)] =
                StampTileByMode(ctxs[static_cast<size_t>(d)], item) ? 1 : 0;
        }
    }

    std::vector<std::vector<std::pair<int32_t, int32_t>>> out(work_lists.size());
    for (size_t d = 0; d < work_lists.size(); ++d) {
        for (size_t i = 0; i < work_lists[d].size(); ++i) {
            if (modified[d][i]) {
                out[d].push_back({work_lists[d][i].tx, work_lists[d][i].ty});
            }
        }
    }
    return out;
}

} // namespace Draw
