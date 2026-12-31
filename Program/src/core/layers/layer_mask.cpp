#include "layer_mask.hpp"
#include "layer_tree.hpp"
#include "../canvas/canvas_grid_ops.hpp"
#include "../base/ui_text_mark.hpp"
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

// Liga a máscara recém-criada. Nasce ativa, mesmo que a anterior desta camada estivesse desativada.
void EnableNewMask(Layer& layer, HistoryItem& item) {
    item.mask_active = HistoryItem::MaskToggle{layer.IsMaskActive(), true};
    layer.EnableMask(true);
    layer.SetMaskActive(true);
    layer.BumpRevision();
}

// Aplica `edit` à máscara e empilha o antes e o depois num passo só. false = nada mudou.
template <typename EditFn>
bool EditMask(Layer& layer, HistoryManager& history, const char* description, EditFn&& edit) {
    HistoryItem item;
    item.type = HistoryType::TileChange;
    item.description = description;
    item.layer_id = layer.Id();
    const SparseGrid before = layer.MaskGrid().ShareTiles();
    edit(layer.MaskGrid());
    layer.MaskGrid().PruneEmptyTiles();
    const SparseGrid& after = layer.MaskGrid();
    for (const auto& [key, tile] : after.Tiles()) {
        const auto old = before.Tiles().find(key);
        const TilePtr old_tile = old == before.Tiles().end() ? nullptr : old->second;
        if (old_tile != tile) {
            item.old_mask_tiles.emplace_back(key, old_tile);
            item.new_mask_tiles.emplace_back(key, tile);
        }
    }
    for (const auto& [key, tile] : before.Tiles()) {
        if (after.Tiles().find(key) == after.Tiles().end()) {
            item.old_mask_tiles.emplace_back(key, tile);
            item.new_mask_tiles.emplace_back(key, nullptr);
        }
    }
    layer.BumpRevision();
    if (item.new_mask_tiles.empty()) {
        return false;
    }
    history.Push(std::move(item));
    return true;
}

// Dentro da folha o que escondia passa a mostrar e vice-versa.
void InvertHidden(SparseGrid& mask, int32_t width, int32_t height) {
    constexpr uint8_t kAllHidden = 255;
    for (int32_t ty = 0; ty * Tile::SIZE < height; ++ty) {
        for (int32_t tx = 0; tx * Tile::SIZE < width; ++tx) {
            Tile* tile = mask.GetOrCreateTile(tx, ty);
            const int32_t columns = std::min<int32_t>(Tile::SIZE, width - tx * Tile::SIZE);
            const int32_t rows = std::min<int32_t>(Tile::SIZE, height - ty * Tile::SIZE);
            for (int32_t y = 0; y < rows; ++y) {
                Color32* row = tile->Data() + static_cast<size_t>(y) * Tile::SIZE;
                for (int32_t x = 0; x < columns; ++x) {
                    row[x] = Color32(0, 0, 0, static_cast<uint8_t>(kAllHidden - row[x].a));
                }
            }
            tile->MarkDirty();
        }
    }
}

// Escreve `value` nos pixels que `selected` esconde (a seleção virada máscara).
void WriteWhere(SparseGrid& mask, const SparseGrid& selected, Color32 value) {
    for (const auto& [key, where] : selected.Tiles()) {
        Tile* tile = mask.GetOrCreateTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        const Color32* from = where->Data();
        Color32* to = tile->Data();
        for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
            if (from[i].a > 0) {
                to[i] = value;
            }
        }
        tile->MarkDirty();
    }
}

bool WriteSelection(Canvas& canvas, HistoryManager& history, int layer_id, const char* description, Color32 value) {
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!LayerMaskOps::Accepts(canvas, layer) || !layer->HasMask() || !canvas.GetSelection().HasSelection()) {
        return false;
    }
    const SparseGrid selected = HiddenFrom(canvas.GetSelection());
    return EditMask(*layer, history, description, [&](SparseGrid& mask) { WriteWhere(mask, selected, value); });
}

bool SwitchActive(Canvas& canvas, HistoryManager& history, int layer_id, bool active) {
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!LayerMaskOps::Accepts(canvas, layer) || !layer->HasMask() || layer->IsMaskActive() == active) {
        return false;
    }
    HistoryItem item;
    item.type = HistoryType::TileChange;
    item.description = active ? DRAW_UI_TEXT("Draw::UiText", "Ativar Máscara") : DRAW_UI_TEXT("Draw::UiText", "Desativar Máscara");
    item.layer_id = layer_id;
    item.mask_active = HistoryItem::MaskToggle{!active, active};
    layer->SetMaskActive(active);
    layer->BumpRevision();
    history.Push(std::move(item));
    return true;
}

} // namespace

bool LayerMaskOps::Accepts(const Canvas& canvas, const Layer* layer) noexcept {
    return layer && !IsLayerLocked(canvas, *layer);
}

bool LayerMaskOps::Add(Canvas& canvas, HistoryManager& history, int layer_id) {
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!Accepts(canvas, layer) || layer->HasMask()) {
        return false;
    }
    layer->MaskGrid().Clear();
    HistoryItem item = MaskItem(*layer, DRAW_UI_TEXT("Draw::UiText", "Criar Máscara"), false, true);
    EnableNewMask(*layer, item);
    history.Push(std::move(item));
    return true;
}

bool LayerMaskOps::AddHidingAll(Canvas& canvas, HistoryManager& history, int layer_id) {
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!Accepts(canvas, layer) || layer->HasMask()) {
        return false;
    }
    layer->MaskGrid().Clear();
    HideRect(layer->MaskGrid(), RectI(0, 0, canvas.Width(), canvas.Height()));
    HistoryItem item = MaskItem(*layer, DRAW_UI_TEXT("Draw::UiText", "Criar Máscara Escondendo Tudo"), false, true);
    EnableNewMask(*layer, item);
    item.new_mask_tiles = ShareAllTiles(layer->MaskGrid());
    item.old_mask_tiles = EmptyFor(item.new_mask_tiles);
    history.Push(std::move(item));
    return true;
}

bool LayerMaskOps::AddFromSelection(Canvas& canvas, HistoryManager& history, int layer_id) {
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!Accepts(canvas, layer) || layer->HasMask() || !canvas.GetSelection().HasSelection()) {
        return false;
    }
    Selection outside = canvas.GetSelection();
    outside.Invert(canvas.Width(), canvas.Height());
    layer->MaskGrid() = outside.HasSelection() ? HiddenFrom(outside) : SparseGrid();
    HistoryItem item = MaskItem(*layer, DRAW_UI_TEXT("Draw::UiText", "Criar Máscara da Seleção"), false, true);
    EnableNewMask(*layer, item);
    item.new_mask_tiles = ShareAllTiles(layer->MaskGrid());
    item.old_mask_tiles = EmptyFor(item.new_mask_tiles);
    history.Push(std::move(item));
    return true;
}

bool LayerMaskOps::Activate(Canvas& canvas, HistoryManager& history, int layer_id) {
    return SwitchActive(canvas, history, layer_id, true);
}

bool LayerMaskOps::Deactivate(Canvas& canvas, HistoryManager& history, int layer_id) {
    return SwitchActive(canvas, history, layer_id, false);
}

bool LayerMaskOps::Invert(Canvas& canvas, HistoryManager& history, int layer_id) {
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!Accepts(canvas, layer) || !layer->HasMask()) {
        return false;
    }
    return EditMask(*layer, history, DRAW_UI_TEXT("Draw::UiText", "Inverter Máscara"),
                    [&](SparseGrid& mask) { InvertHidden(mask, canvas.Width(), canvas.Height()); });
}

bool LayerMaskOps::HideSelection(Canvas& canvas, HistoryManager& history, int layer_id) {
    return WriteSelection(canvas, history, layer_id, DRAW_UI_TEXT("Draw::UiText", "Esconder Seleção na Máscara"), kHidden);
}

bool LayerMaskOps::RevealSelection(Canvas& canvas, HistoryManager& history, int layer_id) {
    return WriteSelection(canvas, history, layer_id, DRAW_UI_TEXT("Draw::UiText", "Mostrar Seleção na Máscara"), Color32::Transparent());
}

Selection LayerMaskOps::ShownSelection(const Canvas& canvas, const Layer& layer) {
    constexpr uint8_t kHalfHidden = 128;
    constexpr Color32 kSelected(255, 255, 255, 255);
    SparseGrid shown;
    RectI bounds;
    for (int32_t ty = 0; ty * Tile::SIZE < canvas.Height(); ++ty) {
        for (int32_t tx = 0; tx * Tile::SIZE < canvas.Width(); ++tx) {
            const Tile* mask = layer.MaskGrid().GetTile(tx, ty);
            Tile* tile = shown.GetOrCreateTile(tx, ty);
            const int32_t left = tx * Tile::SIZE;
            const int32_t top = ty * Tile::SIZE;
            const int32_t columns = std::min<int32_t>(Tile::SIZE, canvas.Width() - left);
            const int32_t rows = std::min<int32_t>(Tile::SIZE, canvas.Height() - top);
            for (int32_t y = 0; y < rows; ++y) {
                const size_t row = static_cast<size_t>(y) * Tile::SIZE;
                for (int32_t x = 0; x < columns; ++x) {
                    if (!mask || mask->Data()[row + x].a < kHalfHidden) {
                        tile->Data()[row + x] = kSelected;
                        bounds.ExpandToInclude(left + x, top + y);
                    }
                }
            }
            tile->MarkDirty();
        }
    }
    shown.PruneEmptyTiles();
    Selection selection;
    selection.SelectMask(std::move(shown), bounds);
    return selection;
}

bool LayerMaskOps::Remove(Canvas& canvas, HistoryManager& history, int layer_id) {
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!Accepts(canvas, layer) || !layer->HasMask()) {
        return false;
    }
    HistoryItem item = MaskItem(*layer, DRAW_UI_TEXT("Draw::UiText", "Excluir Máscara"), true, false);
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
    // Só camada comum guarda pixels próprios: os do Linework seriam refeitos no próximo traço.
    if (!Accepts(canvas, layer) || !layer->HasMask() || layer->Type() != LayerType::Raster) {
        return false;
    }
    HistoryItem item = MaskItem(*layer, DRAW_UI_TEXT("Draw::UiText", "Aplicar Máscara"), true, false);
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
