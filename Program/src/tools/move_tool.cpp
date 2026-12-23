#include "move_tool.hpp"
#include <unordered_set>
#include <cmath>
#include <utility>

namespace Draw {

namespace {

using TileCoords = std::vector<std::pair<int32_t, int32_t>>;
using MovedLayer = MoveTool::MovedLayer;

constexpr char kMoveDescription[] = "Mover Camada";
constexpr char kMoveManyDescription[] = "Mover Camadas";

void CollectKeys(const SparseGrid& grid, std::unordered_set<uint64_t>& keys) {
    for (const auto& [k, _] : grid.Tiles()) {
        keys.insert(k);
    }
}

void KeysToCoords(const std::unordered_set<uint64_t>& keys, TileCoords& out) {
    out.clear();
    out.reserve(keys.size());
    for (uint64_t k : keys) {
        out.emplace_back(SparseGrid::KeyToTileX(k), SparseGrid::KeyToTileY(k));
    }
}

// O ladrilho `key` de `grid`, DIVIDIDO com ela (nullptr se não existe). O histórico guarda o mesmo
// ladrilho em vez de uma cópia de 256 KB: quem escrever nele depois copia antes (ver
// SparseGrid::ShareTiles).
[[nodiscard]] TilePtr SharedTile(const SparseGrid& grid, uint64_t key) {
    const auto it = grid.Tiles().find(key);
    return it == grid.Tiles().end() ? nullptr : it->second;
}

// F25: a máscara anda com a camada, então o mesmo passo de desfazer precisa devolvê-la. Entram os
// ladrilhos da máscara de antes e de depois do deslocamento.
void AppendMaskTiles(const SparseGrid& before, const SparseGrid& after, HistoryItem& item) {
    std::unordered_set<uint64_t> keys;
    CollectKeys(before, keys);
    CollectKeys(after, keys);
    for (uint64_t k : keys) {
        item.old_mask_tiles.emplace_back(k, SharedTile(before, k));
        item.new_mask_tiles.emplace_back(k, SharedTile(after, k));
    }
}

// A camada pode andar sozinha? (as guardas do mover de uma camada só)
[[nodiscard]] bool CanMoveAlone(const Layer* layer) noexcept {
    return layer && !layer->IsLocked() && layer->IsVisible() && !layer->IsLinework();
}

// Guarda o estado de antes de cada camada que vai andar. `target_ids` vazio = a camada ativa, com as
// guardas de sempre; senão as camadas pedidas (já filtradas por CollectGestureTargets). Camada sem
// nenhum ladrilho não entra; sem nenhuma camada com conteúdo, não há o que mover.
[[nodiscard]] std::vector<MovedLayer> CaptureLayers(Canvas& canvas, const std::vector<int>& target_ids) {
    std::vector<Layer*> layers;
    if (target_ids.empty()) {
        Layer* active = canvas.ActiveLayer();
        if (CanMoveAlone(active)) {
            layers.push_back(active);
        }
    } else {
        for (int id : target_ids) {
            if (Layer* layer = canvas.FindLayerById(id)) {
                layers.push_back(layer);
            }
        }
    }

    std::vector<MovedLayer> captured;
    for (Layer* layer : layers) {
        if (layer->Grid().ActiveTileCount() == 0) {
            continue;
        }
        MovedLayer moved;
        moved.id = layer->Id();
        // Retrato de antes sem copiar pixels: divide os ladrilhos com a camada (o arrasto troca a
        // grade dela inteira a cada passo, então ninguém escreve nos divididos).
        moved.orig_grid = layer->Grid().ShareTiles();
        moved.has_mask = layer->HasMask();
        if (moved.has_mask) {
            moved.orig_mask_grid = layer->MaskGrid().ShareTiles();
        }
        moved.orig_wet_grid = layer->WetGrid().ShareTiles();
        captured.push_back(std::move(moved));
    }
    return captured;
}

// Ladrilhos que um passo do arraste refaz (pixels, máscara e umidade de todas as camadas), com
// folga para os que nascem na borda do deslocamento.
[[nodiscard]] size_t TilesPerDragStep(const std::vector<MovedLayer>& layers) noexcept {
    constexpr size_t kEdgeSlackTiles = 64;
    size_t tiles = kEdgeSlackTiles;
    for (const MovedLayer& moved : layers) {
        tiles += moved.orig_grid.ActiveTileCount() + moved.orig_mask_grid.ActiveTileCount() +
                 moved.orig_wet_grid.ActiveTileCount();
    }
    return tiles;
}

// Fim do arraste: a reserva de buffers volta ao tamanho de sempre.
void RestoreTilePool() noexcept {
    Tile::SetPooledBufferLimit(Tile::MAX_POOLED_BUFFERS);
    Tile::ReleasePooledBuffers();
}

// Põe cada camada no lugar original deslocado de (dx, dy). Soma em `dirty_keys` os ladrilhos de
// antes e de depois.
void ApplyOffset(Canvas& canvas, const std::vector<MovedLayer>& layers, int32_t dx, int32_t dy,
                 std::unordered_set<uint64_t>& dirty_keys) {
    for (const MovedLayer& moved : layers) {
        Layer* layer = canvas.FindLayerById(moved.id);
        if (!layer) {
            continue;
        }
        CollectKeys(layer->Grid(), dirty_keys);
        layer->Grid() = moved.orig_grid.Translated(dx, dy);
        if (moved.has_mask) {
            layer->MaskGrid() = moved.orig_mask_grid.Translated(dx, dy);
        }
        layer->WetGrid() = moved.orig_wet_grid.Translated(dx, dy);
        layer->BumpRevision();
        CollectKeys(layer->Grid(), dirty_keys);
    }
}

// Um item de histórico por camada: ladrilhos de antes e de depois, e os da máscara.
[[nodiscard]] HistoryItem BuildMoveItem(const MovedLayer& moved, const Layer& layer,
                                        std::unordered_set<uint64_t>& dirty_keys) {
    HistoryItem item;
    item.type = HistoryType::TileChange;
    item.description = kMoveDescription;
    item.layer_id = moved.id;

    std::unordered_set<uint64_t> keys;
    CollectKeys(moved.orig_grid, keys);
    CollectKeys(layer.Grid(), keys);
    for (uint64_t k : keys) {
        item.old_tiles.emplace_back(k, SharedTile(moved.orig_grid, k));
        item.new_tiles.emplace_back(k, SharedTile(layer.Grid(), k));
    }
    if (moved.has_mask) {
        AppendMaskTiles(moved.orig_mask_grid, layer.MaskGrid(), item);
    }
    dirty_keys.insert(keys.begin(), keys.end());
    return item;
}

// Grava o gesto como UM passo de desfazer (um item por camada, juntos) e anexa a seleção, que andou
// com a tinta. false = nenhuma camada sobrou para registrar.
bool RecordMove(Canvas& canvas, HistoryManager& history, const std::vector<MovedLayer>& layers,
                const Selection& selection_before, std::unordered_set<uint64_t>& dirty_keys) {
    std::vector<HistoryItem> parts;
    for (const MovedLayer& moved : layers) {
        if (const Layer* layer = canvas.FindLayerById(moved.id)) {
            parts.push_back(BuildMoveItem(moved, *layer, dirty_keys));
        }
    }
    if (parts.empty()) {
        return false;
    }
    history.PushCompound(kMoveManyDescription, std::move(parts));
    history.AttachSelectionToLast(selection_before.SharedSnapshot(), canvas.GetSelection().SharedSnapshot());
    return true;
}

} // namespace

bool MoveTool::MousePress(Canvas& canvas, Vec2 canvas_pos, const std::vector<int>& target_ids) {
    layers_ = CaptureLayers(canvas, target_ids);
    is_active_ = !layers_.empty();
    if (!is_active_) {
        return false;
    }

    start_pos_ = canvas_pos;
    last_dx_ = 0;
    last_dy_ = 0;
    requested_dx_ = 0;
    requested_dy_ = 0;
    // Cada passo do arraste solta e refaz todos os ladrilhos das camadas: os soltos ficam na
    // reserva para o passo seguinte (medição no ROADMAP, "Mover camada e grupo").
    Tile::SetPooledBufferLimit(TilesPerDragStep(layers_));

    had_selection_ = canvas.GetSelection().HasSelection();
    orig_selection_ = had_selection_ ? canvas.GetSelection().SharedSnapshot() : Selection();
    return true;
}

bool MoveTool::MouseMove(Canvas& canvas, Vec2 canvas_pos, TileCoords& out_dirty_tiles) {
    return RequestMove(canvas_pos) && ApplyRequestedMove(canvas, out_dirty_tiles);
}

bool MoveTool::RequestMove(Vec2 canvas_pos) {
    if (!is_active_) {
        return false;
    }

    const int32_t dx = static_cast<int32_t>(std::round(canvas_pos.x - start_pos_.x));
    const int32_t dy = static_cast<int32_t>(std::round(canvas_pos.y - start_pos_.y));
    if (dx == requested_dx_ && dy == requested_dy_) {
        return false;
    }
    requested_dx_ = dx;
    requested_dy_ = dy;
    return true;
}

bool MoveTool::ApplyRequestedMove(Canvas& canvas, TileCoords& out_dirty_tiles) {
    if (!is_active_ || (requested_dx_ == last_dx_ && requested_dy_ == last_dy_)) {
        return false;
    }
    const int32_t dx = requested_dx_;
    const int32_t dy = requested_dy_;

    std::unordered_set<uint64_t> dirty_keys;
    ApplyOffset(canvas, layers_, dx, dy, dirty_keys);

    if (had_selection_) {
        canvas.GetSelection().AssignShared(orig_selection_);
        canvas.GetSelection().Translate(dx, dy);
    }

    last_dx_ = dx;
    last_dy_ = dy;
    KeysToCoords(dirty_keys, out_dirty_tiles);
    return true;
}

bool MoveTool::MouseRelease(Canvas& canvas, HistoryManager& history, TileCoords& out_dirty_tiles) {
    if (!is_active_) {
        return false;
    }
    is_active_ = false;
    RestoreTilePool();

    if (last_dx_ == 0 && last_dy_ == 0) {
        layers_.clear();
        return false;
    }

    std::unordered_set<uint64_t> dirty_keys;
    const bool recorded = RecordMove(canvas, history, layers_, orig_selection_, dirty_keys);
    layers_.clear();
    if (!recorded) {
        return false;
    }
    KeysToCoords(dirty_keys, out_dirty_tiles);
    return true;
}

void MoveTool::Cancel(Canvas& canvas, TileCoords& out_dirty_tiles) {
    if (!is_active_) {
        return;
    }
    is_active_ = false;
    RestoreTilePool();

    std::unordered_set<uint64_t> dirty_keys;
    ApplyOffset(canvas, layers_, 0, 0, dirty_keys);
    layers_.clear();

    if (had_selection_) {
        canvas.GetSelection() = std::move(orig_selection_);
    }
    KeysToCoords(dirty_keys, out_dirty_tiles);
}

bool MoveTool::Nudge(Canvas& canvas, HistoryManager& history, int32_t dx, int32_t dy,
                     TileCoords& out_dirty_tiles, const std::vector<int>& target_ids) {
    if (dx == 0 && dy == 0) {
        return false;
    }
    const std::vector<MovedLayer> layers = CaptureLayers(canvas, target_ids);
    if (layers.empty()) {
        return false;
    }

    Selection selection_before;
    if (canvas.GetSelection().HasSelection()) {
        selection_before = canvas.GetSelection().SharedSnapshot();
    }

    std::unordered_set<uint64_t> dirty_keys;
    ApplyOffset(canvas, layers, dx, dy, dirty_keys);
    if (canvas.GetSelection().HasSelection()) {
        canvas.GetSelection().Translate(dx, dy);
    }

    if (!RecordMove(canvas, history, layers, selection_before, dirty_keys)) {
        return false;
    }
    KeysToCoords(dirty_keys, out_dirty_tiles);
    return true;
}

} // namespace Draw
