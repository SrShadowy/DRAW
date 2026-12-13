#include "move_tool.hpp"
#include <unordered_set>
#include <cmath>
#include <utility>

namespace Draw {

namespace {

// F25: a máscara anda com a camada, então o mesmo passo de desfazer precisa devolvê-la. Entram os
// ladrilhos da máscara de antes e de depois do deslocamento.
void AppendMaskTiles(const SparseGrid& before, const SparseGrid& after, HistoryItem& item) {
    std::unordered_set<uint64_t> keys;
    for (const auto& [k, _] : before.Tiles()) {
        keys.insert(k);
    }
    for (const auto& [k, _] : after.Tiles()) {
        keys.insert(k);
    }
    for (uint64_t k : keys) {
        const int32_t tx = SparseGrid::KeyToTileX(k);
        const int32_t ty = SparseGrid::KeyToTileY(k);
        const Tile* old_t = before.GetTile(tx, ty);
        const Tile* new_t = after.GetTile(tx, ty);
        item.old_mask_tiles.emplace_back(k, old_t ? std::make_shared<Tile>(*old_t) : nullptr);
        item.new_mask_tiles.emplace_back(k, new_t ? std::make_shared<Tile>(*new_t) : nullptr);
    }
}

} // namespace

bool MoveTool::MousePress(Canvas& canvas, Vec2 canvas_pos) {
    Layer* layer = canvas.ActiveLayer();
    if (!layer || layer->IsLocked() || !layer->IsVisible() || layer->IsLinework()) {
        is_active_ = false;
        return false;
    }

    if (layer->Grid().ActiveTileCount() == 0) {
        is_active_ = false;
        return false;
    }

    is_active_ = true;
    active_layer_id_ = layer->Id();
    start_pos_ = canvas_pos;
    last_dx_ = 0;
    last_dy_ = 0;

    orig_grid_ = layer->Grid();
    has_mask_ = layer->HasMask();
    if (has_mask_) {
        orig_mask_grid_ = layer->MaskGrid();
    }
    orig_wet_grid_ = layer->WetGrid();

    had_selection_ = canvas.GetSelection().HasSelection();
    if (had_selection_) {
        orig_selection_ = canvas.GetSelection();
    }

    return true;
}

bool MoveTool::MouseMove(Canvas& canvas, Vec2 canvas_pos,
                         std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles) {
    if (!is_active_) {
        return false;
    }

    int32_t dx = static_cast<int32_t>(std::round(canvas_pos.x - start_pos_.x));
    int32_t dy = static_cast<int32_t>(std::round(canvas_pos.y - start_pos_.y));

    if (dx == last_dx_ && dy == last_dy_) {
        return false;
    }

    Layer* layer = canvas.FindLayerById(active_layer_id_);
    if (!layer) {
        is_active_ = false;
        return false;
    }

    std::unordered_set<uint64_t> dirty_keys;
    for (const auto& [k, _] : layer->Grid().Tiles()) {
        dirty_keys.insert(k);
    }

    layer->Grid() = orig_grid_.Translated(dx, dy);
    if (has_mask_) {
        layer->MaskGrid() = orig_mask_grid_.Translated(dx, dy);
    }
    layer->WetGrid() = orig_wet_grid_.Translated(dx, dy);
    layer->BumpRevision();

    for (const auto& [k, _] : layer->Grid().Tiles()) {
        dirty_keys.insert(k);
    }

    if (had_selection_) {
        canvas.GetSelection() = orig_selection_;
        canvas.GetSelection().Translate(dx, dy);
    }

    last_dx_ = dx;
    last_dy_ = dy;

    out_dirty_tiles.clear();
    out_dirty_tiles.reserve(dirty_keys.size());
    for (uint64_t k : dirty_keys) {
        out_dirty_tiles.emplace_back(SparseGrid::KeyToTileX(k), SparseGrid::KeyToTileY(k));
    }

    return true;
}

bool MoveTool::MouseRelease(Canvas& canvas, HistoryManager& history,
                            std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles) {
    if (!is_active_) {
        return false;
    }
    is_active_ = false;

    if (last_dx_ == 0 && last_dy_ == 0) {
        return false;
    }

    Layer* layer = canvas.FindLayerById(active_layer_id_);
    if (!layer) {
        return false;
    }

    HistoryItem item;
    item.type = HistoryType::TileChange;
    item.description = "Mover Camada";
    item.layer_id = active_layer_id_;

    std::unordered_set<uint64_t> all_keys;
    for (const auto& [k, _] : orig_grid_.Tiles()) {
        all_keys.insert(k);
    }
    for (const auto& [k, _] : layer->Grid().Tiles()) {
        all_keys.insert(k);
    }

    for (uint64_t k : all_keys) {
        int32_t tx = SparseGrid::KeyToTileX(k);
        int32_t ty = SparseGrid::KeyToTileY(k);

        const Tile* old_t = orig_grid_.GetTile(tx, ty);
        const Tile* new_t = layer->Grid().GetTile(tx, ty);

        item.old_tiles.emplace_back(k, old_t ? std::make_shared<Tile>(*old_t) : nullptr);
        item.new_tiles.emplace_back(k, new_t ? std::make_shared<Tile>(*new_t) : nullptr);
    }

    if (has_mask_) {
        AppendMaskTiles(orig_mask_grid_, std::as_const(*layer).MaskGrid(), item);
    }

    // A seleção andou junto com a tinta: o mesmo passo de desfazer devolve as duas.
    const Selection& moved_selection = canvas.GetSelection();
    if (had_selection_ && !orig_selection_.SameState(moved_selection)) {
        item.selection_before = std::make_shared<Selection>(orig_selection_.SharedSnapshot());
        item.selection_after = std::make_shared<Selection>(moved_selection.SharedSnapshot());
    }

    history.Push(std::move(item));

    out_dirty_tiles.clear();
    out_dirty_tiles.reserve(all_keys.size());
    for (uint64_t k : all_keys) {
        out_dirty_tiles.emplace_back(SparseGrid::KeyToTileX(k), SparseGrid::KeyToTileY(k));
    }

    return true;
}

void MoveTool::Cancel(Canvas& canvas, std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles) {
    if (!is_active_) {
        return;
    }
    is_active_ = false;

    Layer* layer = canvas.FindLayerById(active_layer_id_);
    if (!layer) {
        return;
    }

    std::unordered_set<uint64_t> all_keys;
    for (const auto& [k, _] : orig_grid_.Tiles()) {
        all_keys.insert(k);
    }
    for (const auto& [k, _] : layer->Grid().Tiles()) {
        all_keys.insert(k);
    }

    layer->Grid() = std::move(orig_grid_);
    if (has_mask_) {
        layer->MaskGrid() = std::move(orig_mask_grid_);
    }
    layer->WetGrid() = std::move(orig_wet_grid_);
    layer->BumpRevision();

    if (had_selection_) {
        canvas.GetSelection() = std::move(orig_selection_);
    }

    out_dirty_tiles.clear();
    out_dirty_tiles.reserve(all_keys.size());
    for (uint64_t k : all_keys) {
        out_dirty_tiles.emplace_back(SparseGrid::KeyToTileX(k), SparseGrid::KeyToTileY(k));
    }
}

bool MoveTool::Nudge(Canvas& canvas, HistoryManager& history, int32_t dx, int32_t dy,
                     std::vector<std::pair<int32_t, int32_t>>& out_dirty_tiles) {
    if (dx == 0 && dy == 0) {
        return false;
    }

    Layer* layer = canvas.ActiveLayer();
    if (!layer || layer->IsLocked() || !layer->IsVisible() || layer->IsLinework()) {
        return false;
    }
    if (layer->Grid().ActiveTileCount() == 0) {
        return false;
    }

    Selection selection_before;
    if (canvas.GetSelection().HasSelection()) {
        selection_before = canvas.GetSelection().SharedSnapshot();
    }

    SparseGrid old_grid = layer->Grid();
    layer->Grid() = old_grid.Translated(dx, dy);
    SparseGrid old_mask;
    if (layer->HasMask()) {
        old_mask = layer->MaskGrid();
        layer->MaskGrid() = old_mask.Translated(dx, dy);
    }
    layer->WetGrid() = layer->WetGrid().Translated(dx, dy);
    if (canvas.GetSelection().HasSelection()) {
        canvas.GetSelection().Translate(dx, dy);
    }
    layer->BumpRevision();

    HistoryItem item;
    item.type = HistoryType::TileChange;
    item.description = "Mover Camada";
    item.layer_id = layer->Id();

    std::unordered_set<uint64_t> all_keys;
    for (const auto& [k, _] : old_grid.Tiles()) {
        all_keys.insert(k);
    }
    for (const auto& [k, _] : layer->Grid().Tiles()) {
        all_keys.insert(k);
    }

    for (uint64_t k : all_keys) {
        int32_t tx = SparseGrid::KeyToTileX(k);
        int32_t ty = SparseGrid::KeyToTileY(k);

        const Tile* old_t = old_grid.GetTile(tx, ty);
        const Tile* new_t = layer->Grid().GetTile(tx, ty);

        item.old_tiles.emplace_back(k, old_t ? std::make_shared<Tile>(*old_t) : nullptr);
        item.new_tiles.emplace_back(k, new_t ? std::make_shared<Tile>(*new_t) : nullptr);
    }

    if (layer->HasMask()) {
        AppendMaskTiles(old_mask, std::as_const(*layer).MaskGrid(), item);
    }

    if (!selection_before.SameState(canvas.GetSelection())) {
        item.selection_before = std::make_shared<Selection>(std::move(selection_before));
        item.selection_after = std::make_shared<Selection>(canvas.GetSelection().SharedSnapshot());
    }

    history.Push(std::move(item));

    out_dirty_tiles.clear();
    out_dirty_tiles.reserve(all_keys.size());
    for (uint64_t k : all_keys) {
        out_dirty_tiles.emplace_back(SparseGrid::KeyToTileX(k), SparseGrid::KeyToTileY(k));
    }

    return true;
}

} // namespace Draw
