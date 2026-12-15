#include "layer_mask.hpp"
#include "../canvas/canvas_grid_ops.hpp"
#include <algorithm>
#include <unordered_set>

namespace Draw {

namespace {

constexpr Color32 kHidden(0, 0, 0, 255);

using TileList = std::vector<std::pair<uint64_t, TilePtr>>;

// Todos os ladrilhos da grade, divididos com ela (a escrita seguinte copia antes de mexer).
TileList ShareAllTiles(const SparseGrid& grid) {
    TileList tiles;
    tiles.reserve(grid.Tiles().size());
    for (const auto& [key, tile] : grid.Tiles()) {
        tiles.emplace_back(key, tile);
    }
    return tiles;
}

// As mesmas chaves, com "sem ladrilho" do outro lado do passo.
TileList EmptyFor(const TileList& tiles) {
    TileList empty;
    empty.reserve(tiles.size());
    for (const auto& [key, tile] : tiles) {
        empty.emplace_back(key, nullptr);
    }
    return empty;
}

HistoryItem MaskItem(const Layer& layer, const char* description, bool before, bool after) {
    HistoryItem item;
    item.type = HistoryType::TileChange;
    item.description = description;
    item.layer_id = layer.Id();
    item.mask_toggle = HistoryItem::MaskToggle{before, after};
    return item;
}

// Esconde (alfa 255) os pixels de `rect` na máscara, uma linha de ladrilho por vez.
void HideRect(SparseGrid& mask, const RectI& rect) {
    for (int32_t ty = rect.y0 / Tile::SIZE; ty <= (rect.y1 - 1) / Tile::SIZE; ++ty) {
        for (int32_t tx = rect.x0 / Tile::SIZE; tx <= (rect.x1 - 1) / Tile::SIZE; ++tx) {
            Tile* tile = mask.GetOrCreateTile(tx, ty);
            const int32_t left = tx * Tile::SIZE;
            const int32_t top = ty * Tile::SIZE;
            const int32_t x0 = std::max(rect.x0, left) - left;
            const int32_t x1 = std::min(rect.x1, left + Tile::SIZE) - left;
            const int32_t y0 = std::max(rect.y0, top) - top;
            const int32_t y1 = std::min(rect.y1, top + Tile::SIZE) - top;
            Color32* data = tile->Data();
            for (int32_t y = y0; y < y1; ++y) {
                std::fill(data + static_cast<size_t>(y) * Tile::SIZE + x0,
                          data + static_cast<size_t>(y) * Tile::SIZE + x1, kHidden);
            }
            tile->MarkDirty();
        }
    }
}

// Máscara que esconde tudo o que `outside` seleciona (a seleção já invertida).
SparseGrid HiddenFrom(const Selection& outside) {
    SparseGrid mask;
    if (outside.Kind() == SelectionKind::Rect) {
        HideRect(mask, outside.Bounds());
        return mask;
    }
    for (const auto& [key, selected] : outside.MaskGrid().Tiles()) {
        if (!selected) {
            continue;
        }
        Tile* tile = mask.GetOrCreateTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        const Color32* from = selected->Data();
        Color32* to = tile->Data();
        for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
            if (from[i].a > 0) {
                to[i] = kHidden;   // a seleção do DRAW é binária
            }
        }
        tile->MarkDirty();
    }
    mask.PruneEmptyTiles();
    return mask;
}

} // namespace

bool LayerMaskOps::Accepts(const Layer* layer) noexcept {
    return layer && layer->Type() == LayerType::Raster && !layer->IsLinework() && !layer->IsLocked();
}

bool LayerMaskOps::Add(Canvas& canvas, HistoryManager& history, int layer_id) {
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!Accepts(layer) || layer->HasMask()) {
        return false;
    }
    layer->MaskGrid().Clear();
    layer->EnableMask(true);
    layer->BumpRevision();
    history.Push(MaskItem(*layer, "Criar Máscara", false, true));
    return true;
}

bool LayerMaskOps::AddFromSelection(Canvas& canvas, HistoryManager& history, int layer_id) {
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!Accepts(layer) || layer->HasMask() || !canvas.GetSelection().HasSelection()) {
        return false;
    }
    Selection outside = canvas.GetSelection();
    outside.Invert(canvas.Width(), canvas.Height());
    layer->MaskGrid() = outside.HasSelection() ? HiddenFrom(outside) : SparseGrid();
    layer->EnableMask(true);
    layer->BumpRevision();

    HistoryItem item = MaskItem(*layer, "Criar Máscara da Seleção", false, true);
    item.new_mask_tiles = ShareAllTiles(layer->MaskGrid());
    item.old_mask_tiles = EmptyFor(item.new_mask_tiles);
    history.Push(std::move(item));
    return true;
}

bool LayerMaskOps::Remove(Canvas& canvas, HistoryManager& history, int layer_id) {
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!Accepts(layer) || !layer->HasMask()) {
        return false;
    }
    HistoryItem item = MaskItem(*layer, "Excluir Máscara", true, false);
    item.old_mask_tiles = ShareAllTiles(layer->MaskGrid());
    item.new_mask_tiles = EmptyFor(item.old_mask_tiles);
    layer->MaskGrid().Clear();
    layer->EnableMask(false);
    layer->SetMaskPaintTarget(false);
    layer->BumpRevision();
    history.Push(std::move(item));
    return true;
}

bool LayerMaskOps::Apply(Canvas& canvas, HistoryManager& history, int layer_id) {
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!Accepts(layer) || !layer->HasMask()) {
        return false;
    }
    HistoryItem item = MaskItem(*layer, "Aplicar Máscara", true, false);
    item.old_mask_tiles = ShareAllTiles(layer->MaskGrid());
    item.new_mask_tiles = EmptyFor(item.old_mask_tiles);

    // Só onde há máscara E pixel a cor muda. Cada ladrilho é resolvido uma vez, fora do laço de pixel.
    for (const auto& [key, mask_tile] : item.old_mask_tiles) {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        const Tile* before = static_cast<const SparseGrid&>(layer->Grid()).GetTile(tx, ty);
        if (!mask_tile || !before) {
            continue;
        }
        item.old_tiles.emplace_back(key, std::make_shared<Tile>(*before));
        Tile* color = layer->Grid().GetTile(tx, ty);
        BakeMaskTile(*color, *mask_tile);
        item.new_tiles.emplace_back(key, std::make_shared<Tile>(*color));
    }
    layer->Grid().PruneEmptyTiles();
    layer->MaskGrid().Clear();
    layer->EnableMask(false);
    layer->SetMaskPaintTarget(false);
    layer->BumpRevision();
    history.Push(std::move(item));
    return true;
}

} // namespace Draw
