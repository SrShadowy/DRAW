#include "history_operations.hpp"
#include "linework_rasterizer.hpp"

namespace Draw {

namespace {

void ExecuteAddOrRemoveTransition(Canvas& canvas, const HistoryItem& item, bool insert_layer) {
    if (insert_layer) {
        if (item.layer_snapshot) {
            canvas.InsertLayer(item.original_index, item.layer_snapshot);
        }
        return;
    }

    const int idx = canvas.FindLayerIndexById(item.layer_id);
    if (idx >= 0) {
        canvas.RemoveLayer(static_cast<size_t>(idx));
    }
}

void ExecuteMoveLayerTransition(Canvas& canvas, const HistoryItem& item, bool is_undo) {
    const int current_idx = canvas.FindLayerIndexById(item.layer_id);
    if (current_idx < 0) {
        return;
    }
    const size_t destination = is_undo ? item.original_index : item.target_index;
    canvas.MoveLayer(static_cast<size_t>(current_idx), destination);
}

void ExecuteMergeDownTransition(Canvas& canvas, const HistoryItem& item, bool is_undo) {
    const int idx = canvas.FindLayerIndexById(item.layer_id);
    if (is_undo) {
        if (idx >= 0) {
            canvas.ReplaceLayer(static_cast<size_t>(idx), item.second_layer_snapshot);
            canvas.InsertLayer(static_cast<size_t>(idx + 1), item.layer_snapshot);
        }
        return;
    }

    if (idx > 0) {
        canvas.MergeLayerDown(static_cast<size_t>(idx));
    }
}

void ExecuteLineworkTransition(Canvas& canvas, const HistoryItem& item, bool is_undo) {
    Layer* layer = canvas.FindLayerById(item.layer_id);
    if (!layer || !layer->Linework() || !item.linework_change) {
        return;
    }
    LineworkModel& model = *layer->Linework();
    const RectI dirty = is_undo ? item.linework_change->Revert(model) : item.linework_change->Reapply(model);
    RasterizeLineworkArea(*layer, dirty);
}

} // namespace

void ApplyLayerPropertyTransition(Layer& layer,
                                  const LayerPropertyChangeData& change,
                                  bool revert) {
    switch (change.prop) {
        case LayerPropertyType::Opacity: {
            layer.SetOpacity(revert ? change.old_opacity : change.new_opacity);
            break;
        }
        case LayerPropertyType::BlendMode: {
            layer.SetBlendMode(revert ? change.old_blend : change.new_blend);
            break;
        }
        case LayerPropertyType::Visibility: {
            layer.SetVisible(revert ? change.old_bool : change.new_bool);
            break;
        }
        case LayerPropertyType::Clipping: {
            layer.SetClippingGroup(revert ? change.old_bool : change.new_bool);
            break;
        }
        case LayerPropertyType::LockTransparency: {
            layer.SetLockTransparency(revert ? change.old_bool : change.new_bool);
            break;
        }
        case LayerPropertyType::Reference: {
            layer.SetReference(revert ? change.old_bool : change.new_bool);
            break;
        }
        case LayerPropertyType::Locked: {
            layer.SetLocked(revert ? change.old_bool : change.new_bool);
            break;
        }
        case LayerPropertyType::Name: {
            layer.SetName(revert ? change.old_name : change.new_name);
            break;
        }
        case LayerPropertyType::LayerColorEnabled: {
            layer.SetLayerColorEnabled(revert ? change.old_bool : change.new_bool);
            break;
        }
        case LayerPropertyType::LayerColorChange: {
            layer.SetLayerColor(revert ? change.old_color : change.new_color);
            layer.SetSubColor(revert ? change.old_sub_color : change.new_sub_color);
            break;
        }
    }
}

void ApplyGridSnapshotSet(SparseGrid& grid, const std::vector<std::pair<uint64_t, TilePtr>>& tiles) {
    for (const auto& [key, tile] : tiles) {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        if (!tile) {
            grid.RemoveTile(tx, ty);
        } else {
            Tile* dst = grid.GetOrCreateTile(tx, ty);
            if (dst) {
                *dst = *tile;
            }
        }
    }
    grid.PruneEmptyTiles();
}

void ApplyTileSnapshotSet(Canvas& canvas,
                          int layer_id,
                          const std::vector<std::pair<uint64_t, TilePtr>>& tiles,
                          const std::vector<std::pair<uint64_t, TilePtr>>& wet_tiles) {
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!layer) {
        return;
    }

    layer->BumpRevision();
    ApplyGridSnapshotSet(layer->Grid(), tiles);
    if (!wet_tiles.empty()) {
        ApplyGridSnapshotSet(layer->WetGrid(), wet_tiles);
    }
}

void ApplyCropSnapshot(Canvas& canvas,
                       int32_t width,
                       int32_t height,
                       const std::vector<std::pair<int, SparseGrid>>& grids,
                       const std::vector<std::pair<int, LineworkModel>>& models) {
    canvas.Resize(width, height);
    for (const auto& [lid, grid] : grids) {
        Layer* layer = canvas.FindLayerById(lid);
        if (layer) {
            layer->Grid() = grid;
            layer->Grid().PruneEmptyTiles();
            layer->BumpRevision();
        }
    }
    // Restaura os nós e RE-deriva o grid a partir deles: modelo e pixels nunca divergem.
    // Limitacao declarada: se a camada nao existir mais ou nao for Linework, o modelo nao e
    // restaurado. Na pilha linear de undo, Add/Remove sao desfeitos ANTES do Crop, entao isso
    // so ocorreria com um historico corrompido; CropCanvasData nao guarda estrutura de camadas.
    for (const auto& [lid, model] : models) {
        Layer* layer = canvas.FindLayerById(lid);
        if (layer && layer->Linework()) {
            *layer->Linework() = model;
            RasterizeLineworkInCanvas(*layer->Linework(), layer->Grid(), width, height);
            layer->BumpRevision();
        }
    }
}

void ExecuteHistoryTransition(Canvas& canvas, const HistoryItem& item, bool is_undo) {
    switch (item.type) {
        case HistoryType::AddLayer: {
            ExecuteAddOrRemoveTransition(canvas, item, !is_undo);
            break;
        }
        case HistoryType::RemoveLayer: {
            ExecuteAddOrRemoveTransition(canvas, item, is_undo);
            break;
        }
        case HistoryType::MoveLayer: {
            ExecuteMoveLayerTransition(canvas, item, is_undo);
            break;
        }
        case HistoryType::MergeDown: {
            ExecuteMergeDownTransition(canvas, item, is_undo);
            break;
        }
        case HistoryType::TileChange: {
            const auto& tiles = is_undo ? item.old_tiles : item.new_tiles;
            const auto& wet_tiles = is_undo ? item.old_wet_tiles : item.new_wet_tiles;
            ApplyTileSnapshotSet(canvas, item.layer_id, tiles, wet_tiles);
            break;
        }
        case HistoryType::LayerProperty: {
            Layer* layer = canvas.FindLayerById(item.layer_id);
            if (layer) {
                ApplyLayerPropertyTransition(*layer, item.property_change, is_undo);
            }
            break;
        }
        case HistoryType::CropCanvas: {
            if (item.crop_data) {
                const int32_t w = is_undo ? item.crop_data->old_width : item.crop_data->new_width;
                const int32_t h = is_undo ? item.crop_data->old_height : item.crop_data->new_height;
                const auto& grids = is_undo ? item.crop_data->old_layer_grids : item.crop_data->new_layer_grids;
                const auto& models = is_undo ? item.crop_data->old_linework : item.crop_data->new_linework;
                ApplyCropSnapshot(canvas, w, h, grids, models);
                const auto& wet = is_undo ? item.crop_data->old_wet_grids : item.crop_data->new_wet_grids;
                for (const auto& [lid, grid] : wet) {
                    if (Layer* layer = canvas.FindLayerById(lid)) {
                        layer->WetGrid() = grid;
                    }
                }
            }
            break;
        }
        case HistoryType::LineworkChange: {
            ExecuteLineworkTransition(canvas, item, is_undo);
            break;
        }
    }
}

} // namespace Draw
