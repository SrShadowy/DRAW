#include "history_manager.hpp"
#include "history_operations.hpp"
#include "../base/ui_text_mark.hpp"
#include <unordered_set>

namespace Draw {

namespace {

size_t LayerMemoryBytes(const LayerPtr& layer) noexcept {
    if (!layer) {
        return 0;
    }
    size_t bytes = layer->Grid().ActiveTileCount() * Tile::BYTE_SIZE;
    if (layer->HasMask()) {
        bytes += layer->MaskGrid().ActiveTileCount() * Tile::BYTE_SIZE;
    }
    bytes += layer->WetGrid().ActiveTileCount() * Tile::BYTE_SIZE;
    // Snapshots de camada (Add/Remove/MergeDown) tambem carregam o modelo vetorial.
    if (const LineworkModel* model = layer->Linework()) {
        bytes += model->Bytes();
    }
    return bytes;
}

size_t SelectionMemoryBytes(const std::shared_ptr<Selection>& selection) noexcept {
    if (!selection) {
        return 0;
    }
    // A máscara é o que pesa; tipo e caixa cabem no sizeof. Ladrilhos divididos são contados uma
    // vez por cópia (conservador contra o orçamento de 512 MB).
    return sizeof(Selection) + selection->MaskGrid().ActiveTileCount() * Tile::BYTE_SIZE;
}

} // namespace

size_t CropCanvasData::Bytes() const noexcept {
    size_t bytes = sizeof(CropCanvasData);
    std::unordered_set<const Tile*> counted;
    const auto add_grids = [&](const std::vector<std::pair<int, SparseGrid>>& grids) {
        for (const auto& [id, grid] : grids) {
            for (const auto& [key, tile] : grid.Tiles()) {
                if (tile && counted.insert(tile.get()).second) {
                    bytes += Tile::BYTE_SIZE;
                }
            }
        }
    };
    add_grids(old_layer_grids);
    add_grids(new_layer_grids);
    add_grids(old_mask_grids);
    add_grids(new_mask_grids);
    add_grids(old_wet_grids);
    add_grids(new_wet_grids);
    for (const auto& [id, model] : old_linework) {
        bytes += model.Bytes();
    }
    for (const auto& [id, model] : new_linework) {
        bytes += model.Bytes();
    }
    return bytes;
}

size_t HistoryItem::Bytes() const noexcept {
    size_t b = sizeof(HistoryItem) + description.size();
    for (const auto* set : {&old_tiles, &new_tiles, &old_wet_tiles, &new_wet_tiles, &old_mask_tiles,
                            &new_mask_tiles}) {
        for (const auto& [k, t] : *set) {
            if (t) {
                b += Tile::BYTE_SIZE + sizeof(uint64_t);
            }
        }
    }
    b += LayerMemoryBytes(layer_snapshot);
    b += LayerMemoryBytes(second_layer_snapshot);
    if (crop_data) {
        b += crop_data->Bytes();
    }
    if (linework_change) {
        b += linework_change->Bytes();
    }
    b += SelectionMemoryBytes(selection_before);
    b += SelectionMemoryBytes(selection_after);
    if (parts) {
        for (const HistoryItem& part : *parts) {
            b += part.Bytes();
        }
    }
    return b;
}

void HistoryManager::PushCompound(std::string description, std::vector<HistoryItem> parts) {
    if (parts.empty()) {
        return;
    }
    if (parts.size() == 1) {
        Push(std::move(parts.front()));
        return;
    }
    HistoryItem item;
    item.type = HistoryType::Compound;
    item.description = std::move(description);
    item.parts = std::make_shared<std::vector<HistoryItem>>(std::move(parts));
    Push(std::move(item));
}

void HistoryManager::BeginBatch() noexcept {
    ++batch_depth_;
}

void HistoryManager::EndBatch(std::string description) {
    if (batch_depth_ == 0) {
        return;
    }
    if (--batch_depth_ > 0) {
        return;
    }
    std::vector<HistoryItem> parts = std::move(batch_);
    batch_.clear();
    PushCompound(std::move(description), std::move(parts));
}

void HistoryManager::NotifyBeforeChange() {
    if (!before_change_) {
        return;
    }
    // Sai da variável antes de rodar: o aviso costuma empilhar o próprio passo (Push de novo).
    const std::function<void()> hook = std::move(before_change_);
    before_change_ = nullptr;
    hook();
}

void HistoryManager::Push(HistoryItem item) {
    if (batch_depth_ > 0) {
        batch_.push_back(std::move(item));
        return;
    }
    NotifyBeforeChange();
    const size_t item_bytes = item.Bytes();
    current_bytes_ += item_bytes;
    undo_stack_.push_back(std::move(item));

    DropRedo();
    PruneIfNeeded(max_bytes_);
}

void HistoryManager::DropRedo() {
    for (const auto& it : redo_stack_) {
        const size_t b = it.Bytes();
        current_bytes_ = (current_bytes_ > b) ? (current_bytes_ - b) : 0;
    }
    redo_stack_.clear();
}

void HistoryManager::ReleaseMemory(size_t keep_bytes) {
    DropRedo();
    PruneIfNeeded(keep_bytes);
}

void HistoryManager::PruneIfNeeded(size_t max_bytes) {
    while ((current_bytes_ > max_bytes || undo_stack_.size() > max_steps_) && undo_stack_.size() > 1) {
        const size_t b = undo_stack_.front().Bytes();
        current_bytes_ = (current_bytes_ > b) ? (current_bytes_ - b) : 0;
        undo_stack_.erase(undo_stack_.begin());
        dropped_old_steps_ = true;
    }
}

void HistoryManager::Clear() noexcept {
    undo_stack_.clear();
    redo_stack_.clear();
    current_bytes_ = 0;
    dropped_old_steps_ = false;
}

void HistoryManager::RecordAddLayer(size_t index, LayerPtr layer) {
    if (!layer) {
        return;
    }
    HistoryItem item;
    item.type = HistoryType::AddLayer;
    item.description = DRAW_UI_TEXT("Draw::UiText", "Nova Camada");
    item.layer_id = layer->Id();
    item.original_index = index;
    item.layer_snapshot = layer;
    Push(std::move(item));
}

void HistoryManager::RecordRemoveLayer(size_t index, LayerPtr layer) {
    if (!layer) {
        return;
    }
    HistoryItem item;
    item.type = HistoryType::RemoveLayer;
    item.description = DRAW_UI_TEXT("Draw::UiText", "Excluir Camada");
    item.layer_id = layer->Id();
    item.original_index = index;
    item.layer_snapshot = layer;
    Push(std::move(item));
}

void HistoryManager::RecordMoveLayer(const Canvas& canvas, int layer_id, LayerArrangement before) {
    LayerArrangement after = CaptureArrangement(canvas);
    if (before == after) {
        return;
    }
    HistoryItem item;
    item.type = HistoryType::MoveLayer;
    item.description = DRAW_UI_TEXT("Draw::UiText", "Mover Camada");
    item.layer_id = layer_id;
    item.old_places = std::move(before);
    item.new_places = std::move(after);
    Push(std::move(item));
}

void HistoryManager::RecordMergeDown(LayerPtr upper, LayerPtr lower_before) {
    HistoryItem item;
    item.type = HistoryType::MergeDown;
    item.description = DRAW_UI_TEXT("Draw::UiText", "Mesclar Camada Abaixo");
    item.layer_id = upper->Id();
    item.layer_snapshot = upper;
    item.second_layer_snapshot = lower_before;
    Push(std::move(item));
}

void HistoryManager::RecordCrop(std::shared_ptr<CropCanvasData> crop_data) {
    HistoryItem item;
    item.type = HistoryType::CropCanvas;
    item.description = DRAW_UI_TEXT("Draw::UiText", "Recortar Canvas");
    item.crop_data = std::move(crop_data);
    Push(std::move(item));
}

void HistoryManager::RecordCanvasResize(std::shared_ptr<CropCanvasData> resize_data, std::string description) {
    HistoryItem item;
    item.type = HistoryType::ResizeCanvas;
    item.description = std::move(description);
    item.crop_data = std::move(resize_data);
    Push(std::move(item));
}

bool HistoryManager::RecordSelection(Selection before, Selection after, std::string description) {
    if (before.SameState(after)) {
        return false;
    }
    HistoryItem item;
    item.type = HistoryType::SelectionChange;
    item.description = std::move(description);
    item.selection_before = std::make_shared<Selection>(std::move(before));
    item.selection_after = std::make_shared<Selection>(std::move(after));
    Push(std::move(item));
    return true;
}

void HistoryManager::AttachSelectionToLast(Selection before, Selection after) {
    if (undo_stack_.empty() || (undo_stack_.back().selection_before && undo_stack_.back().selection_after)) {
        return;
    }
    if (before.SameState(after)) {
        return;
    }

    HistoryItem& last = undo_stack_.back();
    const size_t before_bytes = last.Bytes();
    current_bytes_ = (current_bytes_ > before_bytes) ? (current_bytes_ - before_bytes) : 0;
    last.selection_before = std::make_shared<Selection>(std::move(before));
    last.selection_after = std::make_shared<Selection>(std::move(after));
    current_bytes_ += last.Bytes();
    PruneIfNeeded(max_bytes_);
}

bool HistoryManager::Undo(Canvas& canvas) {
    NotifyBeforeChange();
    if (undo_stack_.empty()) {
        return false;
    }

    HistoryItem item = std::move(undo_stack_.back());
    undo_stack_.pop_back();
    ExecuteHistoryTransition(canvas, item, /*is_undo=*/true);
    redo_stack_.push_back(std::move(item));
    return true;
}

bool HistoryManager::Redo(Canvas& canvas) {
    NotifyBeforeChange();
    if (redo_stack_.empty()) {
        return false;
    }

    HistoryItem item = std::move(redo_stack_.back());
    redo_stack_.pop_back();
    ExecuteHistoryTransition(canvas, item, /*is_undo=*/false);
    undo_stack_.push_back(std::move(item));
    return true;
}

} // namespace Draw
