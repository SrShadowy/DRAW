#include "history_operations.hpp"
#include "../linework/linework_rasterizer.hpp"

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
    ApplyArrangement(canvas, is_undo ? item.old_places : item.new_places);
}

void ExecuteMergeDownTransition(Canvas& canvas, const HistoryItem& item, bool is_undo) {
    if (is_undo) {
        // Quem ficou no documento é a de baixo. Cópias: refazer muda as duas camadas, e o próximo
        // desfazer precisa delas como eram.
        const int lower_idx = canvas.FindLayerIndexById(item.second_layer_snapshot->Id());
        if (lower_idx >= 0) {
            canvas.ReplaceLayer(static_cast<size_t>(lower_idx), item.second_layer_snapshot->Clone());
            canvas.InsertLayer(static_cast<size_t>(lower_idx + 1), item.layer_snapshot->Clone());
        }
        return;
    }

    const int idx = canvas.FindLayerIndexById(item.layer_id);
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
    RasterizeLineworkArea(*layer, dirty, LineworkPaintLimits(canvas.Width(), canvas.Height()));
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
            layer.SetIsolated(revert ? change.old_bool : change.new_bool);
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
        case LayerPropertyType::Border: {
            layer.SetBorder(revert ? change.old_border : change.new_border);
            break;
        }
    }
}

void ApplyGridSnapshotSet(SparseGrid& grid, const std::vector<std::pair<uint64_t, TilePtr>>& tiles) {
    for (const auto& [key, tile] : tiles) {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        // O ladrilho do passo entra na grade DIVIDIDO com o histórico, sem copiar 256 KB (ver
        // SparseGrid::ShareTiles): quem escrever nele depois copia antes, então o passo guardado
        // não muda.
        grid.RemoveTile(tx, ty);
        if (tile) {
            grid.InsertTile(tx, ty, tile);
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

namespace {

// F25: a máscara da camada volta ao estado do passo (ladrilhos e liga/desliga).
void ApplyMaskSnapshot(Canvas& canvas, const HistoryItem& item, bool is_undo) {
    Layer* layer = canvas.FindLayerById(item.layer_id);
    if (!layer) {
        return;
    }
    const auto& mask_tiles = is_undo ? item.old_mask_tiles : item.new_mask_tiles;
    if (!mask_tiles.empty()) {
        ApplyGridSnapshotSet(layer->MaskGrid(), mask_tiles);
    }
    if (item.mask_toggle) {
        layer->EnableMask(is_undo ? item.mask_toggle->before : item.mask_toggle->after);
    }
    if (item.mask_active) {
        layer->SetMaskActive(is_undo ? item.mask_active->before : item.mask_active->after);
    }
    layer->BumpRevision();
}

} // namespace

void CaptureCanvasSizeSnapshot(const Canvas& canvas, CropCanvasData& data, bool previous) {
    auto& width = previous ? data.old_width : data.new_width;
    auto& height = previous ? data.old_height : data.new_height;
    auto& dpi = previous ? data.old_dpi : data.new_dpi;
    auto& grids = previous ? data.old_layer_grids : data.new_layer_grids;
    auto& masks = previous ? data.old_mask_grids : data.new_mask_grids;
    auto& wet = previous ? data.old_wet_grids : data.new_wet_grids;
    auto& models = previous ? data.old_linework : data.new_linework;

    width = canvas.Width();
    height = canvas.Height();
    dpi = canvas.DPI();
    grids.clear();
    masks.clear();
    wet.clear();
    models.clear();

    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (!layer) {
            continue;
        }
        // O grid de Linework é derivado: guardar o modelo é menor e o undo re-rasteriza.
        // As grades dividem os ladrilhos com a camada (cópia na escrita): o snapshot custa um
        // ponteiro por ladrilho, e só o ladrilho que a camada pintar depois é copiado.
        if (const LineworkModel* model = layer->Linework()) {
            models.emplace_back(layer->Id(), *model);
        } else {
            grids.emplace_back(layer->Id(), layer->Grid().ShareTiles());
        }
        if (layer->HasMask()) {
            masks.emplace_back(layer->Id(), layer->MaskGrid().ShareTiles());
        }
        // Sempre lista a umidade (mesmo vazia): o redo precisa saber que o plano esvaziou.
        wet.emplace_back(layer->Id(), layer->WetGrid().ShareTiles());
    }
}

void ApplyCanvasSizeSnapshot(Canvas& canvas, const CropCanvasData& data, bool is_undo) {
    const int32_t width = is_undo ? data.old_width : data.new_width;
    const int32_t height = is_undo ? data.old_height : data.new_height;
    canvas.Resize(width, height);
    const double dpi = is_undo ? data.old_dpi : data.new_dpi;
    if (dpi > 0) {
        canvas.SetDPI(dpi);
    }

    const auto& grids = is_undo ? data.old_layer_grids : data.new_layer_grids;
    for (const auto& [lid, grid] : grids) {
        Layer* layer = canvas.FindLayerById(lid);
        if (layer) {
            layer->Grid() = grid.ShareTiles();   // o histórico continua intacto: cópia na escrita
            layer->Grid().PruneEmptyTiles();
            layer->BumpRevision();
        }
    }

    const auto& masks = is_undo ? data.old_mask_grids : data.new_mask_grids;
    for (const auto& [lid, grid] : masks) {
        Layer* layer = canvas.FindLayerById(lid);
        if (layer) {
            layer->MaskGrid() = grid.ShareTiles();
            layer->MaskGrid().PruneEmptyTiles();
            layer->BumpRevision();
        }
    }

    // Restaura os nós e RE-deriva o grid a partir deles: modelo e pixels nunca divergem.
    // Limitacao declarada: se a camada nao existir mais ou nao for Linework, o modelo nao e
    // restaurado. Na pilha linear de undo, Add/Remove sao desfeitos ANTES do resize, entao isso
    // so ocorreria com um historico corrompido; CropCanvasData nao guarda estrutura de camadas.
    const auto& models = is_undo ? data.old_linework : data.new_linework;
    for (const auto& [lid, model] : models) {
        Layer* layer = canvas.FindLayerById(lid);
        if (layer && layer->Linework()) {
            *layer->Linework() = model;
            RasterizeLineworkInCanvas(*layer->Linework(), layer->Grid(), width, height);
            layer->BumpRevision();
        }
    }

    const auto& wet = is_undo ? data.old_wet_grids : data.new_wet_grids;
    for (const auto& [lid, grid] : wet) {
        if (Layer* layer = canvas.FindLayerById(lid)) {
            layer->WetGrid() = grid.ShareTiles();
            layer->WetGrid().PruneEmptyTiles();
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
            if (!item.old_mask_tiles.empty() || !item.new_mask_tiles.empty() || item.mask_toggle ||
                item.mask_active) {
                ApplyMaskSnapshot(canvas, item, is_undo);
            }
            break;
        }
        case HistoryType::LayerProperty: {
            Layer* layer = canvas.FindLayerById(item.layer_id);
            if (layer) {
                ApplyLayerPropertyTransition(*layer, item.property_change, is_undo);
            }
            break;
        }
        case HistoryType::CropCanvas:
        case HistoryType::ResizeCanvas: {
            if (item.crop_data) {
                ApplyCanvasSizeSnapshot(canvas, *item.crop_data, is_undo);
            }
            break;
        }
        case HistoryType::LineworkChange: {
            ExecuteLineworkTransition(canvas, item, is_undo);
            if (!item.old_mask_tiles.empty()) {   // mover leva a máscara junto (F25)
                ApplyMaskSnapshot(canvas, item, is_undo);
            }
            break;
        }
        case HistoryType::SelectionChange: {
            break;   // o estado em si é aplicado abaixo, junto com os demais tipos
        }
        case HistoryType::Compound: {
            if (!item.parts) {
                break;
            }
            // Desfazer volta as partes de trás para a frente; refazer segue a ordem do gesto.
            const std::vector<HistoryItem>& parts = *item.parts;
            for (size_t step = 0; step < parts.size(); ++step) {
                const size_t index = is_undo ? parts.size() - 1 - step : step;
                ExecuteHistoryTransition(canvas, parts[index], is_undo);
            }
            break;
        }
    }

    // A seleção é per-user, mas participa do histórico local (I2). Itens que mudam pixels e
    // seleção (mover, transformar, recortar, redimensionar) carregam os dois estados.
    const Selection* selection = is_undo ? item.selection_before.get() : item.selection_after.get();
    if (selection) {
        canvas.GetSelection().AssignShared(*selection);
    }
}

} // namespace Draw
