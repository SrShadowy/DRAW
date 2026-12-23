#include "document_transaction.hpp"

namespace Draw {

// F25 — a parte da transação que cuida da máscara da camada (o traço pintado nela).

void DocumentTransaction::AdoptOldMaskTiles(int layer_id,
                                            const std::unordered_map<uint64_t, TilePtr>& snapshots) {
    if (committed_ || rolled_back_) {
        return;
    }
    if (parent_) {
        parent_->AdoptOldMaskTiles(layer_id, snapshots);
    }
    auto& layer_map = captured_mask_tiles_[layer_id];
    for (const auto& [k, t] : snapshots) {
        layer_map.try_emplace(k, t);
    }
}

void DocumentTransaction::CaptureWrittenTiles(const Layer& layer,
                                              const std::unordered_map<uint64_t, TilePtr>& snapshots) {
    if (layer.PaintsOnMask()) {
        AdoptOldMaskTiles(layer.Id(), snapshots);
    } else {
        CaptureOldTiles(layer.Id(), snapshots);
    }
}

void DocumentTransaction::CommitMaskOnlyLayers() {
    for (const auto& [layer_id, tiles] : captured_mask_tiles_) {
        if (captured_tiles_.find(layer_id) == captured_tiles_.end() &&
            captured_wet_tiles_.find(layer_id) == captured_wet_tiles_.end()) {
            PushTileHistory(layer_id);
        }
    }
}

void DocumentTransaction::RollbackMaskTiles() {
    for (const auto& [layer_id, tiles] : captured_mask_tiles_) {
        Layer* layer = canvas_.FindLayerById(layer_id);
        if (!layer) {
            continue;
        }
        for (const auto& [key, old_tile] : tiles) {
            const int32_t tx = SparseGrid::KeyToTileX(key);
            const int32_t ty = SparseGrid::KeyToTileY(key);
            if (!old_tile) {
                layer->MaskGrid().RemoveTile(tx, ty);
            } else if (Tile* dst = layer->MaskGrid().GetOrCreateTile(tx, ty)) {
                *dst = *old_tile;
            }
        }
        layer->MaskGrid().PruneEmptyTiles();
        layer->BumpRevision();
    }
    captured_mask_tiles_.clear();
}

} // namespace Draw
