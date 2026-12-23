// DocumentTransaction: os retratos de ladrilho (o antes e o depois) que viram um passo do
// histórico. Separado de document_transaction.cpp (teto G5).
#include "document_transaction.hpp"
#include <algorithm>
#include <thread>
#include <utility>
#include <vector>

namespace Draw {

void DocumentTransaction::AdoptOldTiles(int layer_id,
                                        const std::unordered_map<uint64_t, TilePtr>& snapshots) {
    if (committed_ || rolled_back_) {
        return;
    }

    if (parent_) {
        parent_->AdoptOldTiles(layer_id, snapshots);
    }

    auto& layer_map = captured_tiles_[layer_id];
    for (const auto& [k, t] : snapshots) {
        layer_map.try_emplace(k, t);
    }
}

void DocumentTransaction::AdoptNewTiles(int layer_id,
                                        const std::unordered_map<uint64_t, TilePtr>& snapshots) {
    if (committed_ || rolled_back_) {
        return;
    }
    if (parent_) {
        parent_->AdoptNewTiles(layer_id, snapshots);
    }
    auto& layer_map = adopted_new_tiles_[layer_id];
    for (const auto& [k, t] : snapshots) {
        layer_map.try_emplace(k, t);
    }
}

void DocumentTransaction::TouchWetTile(int layer_id, uint64_t key) {
    if (committed_ || rolled_back_) {
        return;
    }
    if (parent_) {
        parent_->TouchWetTile(layer_id, key);
    }
    auto& layer_map = captured_wet_tiles_[layer_id];
    if (layer_map.find(key) == layer_map.end()) {
        Layer* l = canvas_.FindLayerById(layer_id);
        const Tile* orig = l
            ? l->WetGrid().GetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key))
            : nullptr;
        layer_map[key] = orig ? std::make_shared<Tile>(*orig) : nullptr;
    }
}

void DocumentTransaction::AdoptOldWetTiles(int layer_id,
                                           const std::unordered_map<uint64_t, TilePtr>& snapshots) {
    if (committed_ || rolled_back_) {
        return;
    }
    if (parent_) {
        parent_->AdoptOldWetTiles(layer_id, snapshots);
    }
    auto& layer_map = captured_wet_tiles_[layer_id];
    for (const auto& [k, t] : snapshots) {
        layer_map.try_emplace(k, t);
    }
}

void DocumentTransaction::AdoptNewWetTiles(int layer_id,
                                           const std::unordered_map<uint64_t, TilePtr>& snapshots) {
    if (committed_ || rolled_back_) {
        return;
    }
    if (parent_) {
        parent_->AdoptNewWetTiles(layer_id, snapshots);
    }
    auto& layer_map = adopted_new_wet_tiles_[layer_id];
    for (const auto& [k, t] : snapshots) {
        layer_map.try_emplace(k, t);
    }
}

namespace {

// Abaixo disto a cópia dos ladrilhos não compensa abrir a região paralela: com 8, soltar os pincéis de
// 600 e 1500 px ficava de 5 a 8 ms mais lento. Com 4 threads o pincel de 5000 px saiu melhor que com
// todas (medido em 2026-12-22, done.md §3.21).
constexpr int kParallelCopyMinTiles = 128;
constexpr int kMaxCopyThreads = 4;

// Pares (chave, ladrilho atual) para os ladrilhos capturados de uma grade. `adopted_new`, quando
// existe, já traz o "depois" de alguma chave (ex.: os ladrilhos da pincelada em segundo plano).
// As cópias vão em paralelo: o pincel gigante toca centenas de ladrilhos de 256 KB, e uma não depende
// da outra. A ordem das listas é a de `captured`, com qualquer número de threads.
void AppendCurrentTiles(const std::unordered_map<uint64_t, TilePtr>& captured,
                        const std::unordered_map<uint64_t, TilePtr>* adopted_new, const SparseGrid* grid,
                        std::vector<std::pair<uint64_t, TilePtr>>& old_out,
                        std::vector<std::pair<uint64_t, TilePtr>>& new_out) {
    const size_t first = new_out.size();
    std::vector<const Tile*> sources;   // o que falta copiar para new_out[first + i]
    old_out.reserve(old_out.size() + captured.size());
    new_out.reserve(first + captured.size());
    sources.reserve(captured.size());
    for (const auto& [k, old_t] : captured) {
        old_out.emplace_back(k, old_t);
        if (adopted_new) {
            const auto adopted = adopted_new->find(k);
            if (adopted != adopted_new->end()) {
                new_out.emplace_back(k, adopted->second);
                sources.push_back(nullptr);
                continue;
            }
        }
        new_out.emplace_back(k, nullptr);
        sources.push_back(grid ? grid->GetTile(SparseGrid::KeyToTileX(k), SparseGrid::KeyToTileY(k)) : nullptr);
    }
    const int count = static_cast<int>(sources.size());
#if defined(_OPENMP)
    static const int threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, kMaxCopyThreads);
    #pragma omp parallel for schedule(static) num_threads(threads) if(count >= kParallelCopyMinTiles)
#endif
    for (int i = 0; i < count; ++i) {
        const size_t at = static_cast<size_t>(i);
        if (sources[at]) {
            new_out[first + at].second = std::make_shared<Tile>(*sources[at]);
        }
    }
}

} // namespace

void DocumentTransaction::PushTileHistory(int layer_id) {
    const auto color_it = captured_tiles_.find(layer_id);
    const auto wet_it = captured_wet_tiles_.find(layer_id);
    const bool has_color = color_it != captured_tiles_.end() && !color_it->second.empty();
    const bool has_wet = wet_it != captured_wet_tiles_.end() && !wet_it->second.empty();
    const auto mask_it = captured_mask_tiles_.find(layer_id);
    const bool has_mask = mask_it != captured_mask_tiles_.end() && !mask_it->second.empty();
    if (!has_color && !has_wet && !has_mask) {
        return;
    }

    HistoryItem item;
    item.type = HistoryType::TileChange;
    item.description = description_;
    item.layer_id = layer_id;

    Layer* layer = canvas_.FindLayerById(layer_id);
    if (layer) {
        layer->BumpRevision();
    }
    if (has_color) {
        const auto adopted_it = adopted_new_tiles_.find(layer_id);
        const auto* adopted = adopted_it != adopted_new_tiles_.end() ? &adopted_it->second : nullptr;
        AppendCurrentTiles(color_it->second, adopted, layer ? &layer->Grid() : nullptr, item.old_tiles,
                           item.new_tiles);
    }
    if (has_wet) {
        const auto adopted_it = adopted_new_wet_tiles_.find(layer_id);
        const auto* adopted = adopted_it != adopted_new_wet_tiles_.end() ? &adopted_it->second : nullptr;
        AppendCurrentTiles(wet_it->second, adopted, layer ? &layer->WetGrid() : nullptr, item.old_wet_tiles,
                           item.new_wet_tiles);
    }
    if (has_mask) {
        AppendCurrentTiles(mask_it->second, nullptr, layer ? &layer->MaskGrid() : nullptr, item.old_mask_tiles,
                           item.new_mask_tiles);
    }
    history_.Push(std::move(item));
}

} // namespace Draw
