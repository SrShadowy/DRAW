#include "document_transaction.hpp"
#include <cmath>

namespace Draw {

DocumentTransaction::DocumentTransaction(Canvas& canvas,
                                         HistoryManager& history,
                                         std::string description,
                                         DocumentTransaction* parent)
    : canvas_(canvas),
      history_(history),
      description_(std::move(description)),
      parent_(parent) {
}

DocumentTransaction::~DocumentTransaction() {
    if (!committed_ && !rolled_back_) {
        Rollback();
    }
}

DocumentTransaction::DocumentTransaction(DocumentTransaction&& other) noexcept
    : canvas_(other.canvas_),
      history_(other.history_),
      description_(std::move(other.description_)),
      parent_(other.parent_),
      committed_(other.committed_),
      rolled_back_(other.rolled_back_),
      captured_tiles_(std::move(other.captured_tiles_)),
      linework_logs_(std::move(other.linework_logs_)) {
    other.committed_ = true;
}

DocumentTransaction& DocumentTransaction::operator=(DocumentTransaction&& other) noexcept {
    if (this != &other) {
        if (!committed_ && !rolled_back_) {
            Rollback();
        }
        description_ = std::move(other.description_);
        parent_ = other.parent_;
        committed_ = other.committed_;
        rolled_back_ = other.rolled_back_;
        captured_tiles_ = std::move(other.captured_tiles_);
        linework_logs_ = std::move(other.linework_logs_);
        other.committed_ = true;
    }
    return *this;
}

void DocumentTransaction::TouchTile(int layer_id, int32_t tx, int32_t ty) {
    const uint64_t key = SparseGrid::MakeKey(tx, ty);
    TouchTile(layer_id, key);
}

void DocumentTransaction::TouchTile(int layer_id, uint64_t key) {
    if (committed_ || rolled_back_) {
        return;
    }

    if (parent_) {
        parent_->TouchTile(layer_id, key);
    }

    auto& layer_map = captured_tiles_[layer_id];
    if (layer_map.find(key) == layer_map.end()) {
        Layer* l = canvas_.FindLayerById(layer_id);
        const Tile* orig = l
            ? l->Grid().GetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key))
            : nullptr;
        layer_map[key] = orig ? std::make_shared<Tile>(*orig) : nullptr;
    }
}

void DocumentTransaction::TouchPixel(int layer_id, int32_t x, int32_t y) {
    const int32_t tx = static_cast<int32_t>(std::floor(static_cast<double>(x) / Tile::SIZE));
    const int32_t ty = static_cast<int32_t>(std::floor(static_cast<double>(y) / Tile::SIZE));
    TouchTile(layer_id, tx, ty);
}

void DocumentTransaction::TouchRect(int layer_id, const RectI& rect) {
    if (rect.IsEmpty()) {
        return;
    }
    const int32_t tx0 = static_cast<int32_t>(std::floor(static_cast<double>(rect.x0) / Tile::SIZE));
    const int32_t ty0 = static_cast<int32_t>(std::floor(static_cast<double>(rect.y0) / Tile::SIZE));
    const int32_t tx1 = static_cast<int32_t>(std::floor(static_cast<double>(rect.x1) / Tile::SIZE));
    const int32_t ty1 = static_cast<int32_t>(std::floor(static_cast<double>(rect.y1) / Tile::SIZE));

    for (int32_t ty = ty0; ty <= ty1; ++ty) {
        for (int32_t tx = tx0; tx <= tx1; ++tx) {
            TouchTile(layer_id, tx, ty);
        }
    }
}

void DocumentTransaction::CaptureOldTile(int layer_id, uint64_t key, TilePtr old_tile) {
    if (committed_ || rolled_back_) {
        return;
    }

    if (parent_) {
        parent_->CaptureOldTile(layer_id, key, old_tile);
    }

    auto& layer_map = captured_tiles_[layer_id];
    if (layer_map.find(key) == layer_map.end()) {
        layer_map[key] = old_tile ? std::make_shared<Tile>(*old_tile) : nullptr;
    }
}

void DocumentTransaction::CaptureOldTiles(int layer_id, const std::unordered_map<uint64_t, TilePtr>& tiles) {
    for (const auto& [k, t] : tiles) {
        CaptureOldTile(layer_id, k, t);
    }
}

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

void DocumentTransaction::Commit() {
    if (committed_ || rolled_back_) {
        return;
    }
    committed_ = true;
    CommitLineworkLogs();

    if (parent_) {
        // Operação aninhada: delegada à transação pai
        return;
    }

    for (const auto& [layer_id, tiles] : captured_tiles_) {
        if (tiles.empty()) {
            continue;
        }

        HistoryItem item;
        item.type = HistoryType::TileChange;
        item.description = description_;
        item.layer_id = layer_id;

        Layer* layer = canvas_.FindLayerById(layer_id);
        if (layer) {
            layer->BumpRevision();
        }
        for (const auto& [k, old_t] : tiles) {
            item.old_tiles.emplace_back(k, old_t);
            const int32_t tx = SparseGrid::KeyToTileX(k);
            const int32_t ty = SparseGrid::KeyToTileY(k);
            const Tile* new_t = layer ? layer->Grid().GetTile(tx, ty) : nullptr;
            item.new_tiles.emplace_back(k, new_t ? std::make_shared<Tile>(*new_t) : nullptr);
        }
        history_.Push(std::move(item));
    }
}

void DocumentTransaction::Rollback() {
    if (committed_ || rolled_back_) {
        return;
    }
    rolled_back_ = true;
    RollbackLineworkLogs();

    for (const auto& [layer_id, tiles] : captured_tiles_) {
        Layer* layer = canvas_.FindLayerById(layer_id);
        if (!layer) {
            continue;
        }
        layer->BumpRevision();
        for (const auto& [k, old_t] : tiles) {
            const int32_t tx = SparseGrid::KeyToTileX(k);
            const int32_t ty = SparseGrid::KeyToTileY(k);
            if (!old_t) {
                layer->Grid().RemoveTile(tx, ty);
            } else {
                Tile* dst = layer->Grid().GetOrCreateTile(tx, ty);
                if (dst) {
                    *dst = *old_t;
                }
            }
        }
        layer->Grid().PruneEmptyTiles();
    }
    captured_tiles_.clear();
}

Layer* DocumentTransaction::LineworkLayer(int layer_id) noexcept {
    if (committed_ || rolled_back_) {
        return nullptr;
    }
    Layer* layer = canvas_.FindLayerById(layer_id);
    return (layer && layer->Linework()) ? layer : nullptr;
}

LineworkStrokeId DocumentTransaction::AddLineworkStroke(int layer_id, LineworkStroke stroke, RectI* out_dirty) {
    Layer* layer = LineworkLayer(layer_id);
    if (!layer) {
        return kInvalidStrokeId;
    }
    LineworkModel& model = *layer->Linework();
    const LineworkStrokeId id = model.AddStroke(std::move(stroke));
    if (id == kInvalidStrokeId) {
        return kInvalidStrokeId;
    }
    linework_logs_[layer_id].RecordAdd(model, id);
    const RectI dirty = model.FindStroke(id)->bounds;
    RasterizeLineworkArea(*layer, dirty);
    if (out_dirty) {
        *out_dirty = dirty;
    }
    return id;
}

RectI DocumentTransaction::RemoveLineworkStroke(int layer_id, LineworkStrokeId id) {
    Layer* layer = LineworkLayer(layer_id);
    if (!layer) {
        return RectI();
    }
    LineworkModel& model = *layer->Linework();
    const LineworkStroke* existing = model.FindStroke(id);
    const auto index = model.IndexOfStroke(id);
    if (!existing || !index) {
        return RectI();
    }
    LineworkStroke removed = *existing;
    const RectI dirty = model.RemoveStroke(id).value_or(RectI());
    linework_logs_[layer_id].RecordRemove(std::move(removed), *index);
    RasterizeLineworkArea(*layer, dirty);
    return dirty;
}

RectI DocumentTransaction::ReplaceLineworkStroke(int layer_id, LineworkStrokeId id, LineworkStroke updated) {
    Layer* layer = LineworkLayer(layer_id);
    if (!layer) {
        return RectI();
    }
    LineworkModel& model = *layer->Linework();
    const LineworkStroke* existing = model.FindStroke(id);
    if (!existing) {
        return RectI();
    }
    LineworkStroke before = *existing;
    const auto dirty = model.ReplaceStroke(id, std::move(updated));
    if (!dirty) {
        return RectI();
    }
    linework_logs_[layer_id].RecordReplace(std::move(before), model, id);
    RasterizeLineworkArea(*layer, *dirty);
    return *dirty;
}

void DocumentTransaction::CommitLineworkLogs() {
    for (auto& [layer_id, log] : linework_logs_) {
        if (log.Empty()) {
            continue;
        }
        if (parent_) {
            parent_->linework_logs_[layer_id].Append(std::move(log));
            continue;
        }
        HistoryItem item;
        item.type = HistoryType::LineworkChange;
        item.description = description_;
        item.layer_id = layer_id;
        item.linework_change = std::make_shared<LineworkChangeLog>(std::move(log));
        history_.Push(std::move(item));
    }
    linework_logs_.clear();
}

void DocumentTransaction::RollbackLineworkLogs() {
    for (auto& [layer_id, log] : linework_logs_) {
        Layer* layer = canvas_.FindLayerById(layer_id);
        if (!layer || !layer->Linework()) {
            continue;
        }
        RasterizeLineworkArea(*layer, log.Revert(*layer->Linework()));
    }
    linework_logs_.clear();
}

size_t DocumentTransaction::CapturedTileCount() const noexcept {
    size_t count = 0;
    for (const auto& [lid, m] : captured_tiles_) {
        count += m.size();
    }
    return count;
}

size_t DocumentTransaction::EstimatedBytes() const noexcept {
    return CapturedTileCount() * Tile::BYTE_SIZE;
}

} // namespace Draw
