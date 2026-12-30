#include "move_tool_step.hpp"
#include "../core/linework/linework_mapping.hpp"
#include "../core/base/ui_text_mark.hpp"
#include <memory>
#include <utility>

namespace Draw {

namespace {

using MovedLayer = MoveTool::MovedLayer;

constexpr char kMoveDescription[] = DRAW_UI_TEXT("Draw::UiText", "Mover Camada");

// F25/F21h: a máscara e a umidade andam com a camada, então o mesmo passo de desfazer precisa
// devolvê-las. Entram os ladrilhos de antes e de depois do deslocamento.
void AppendGridTiles(const SparseGrid& before, const SparseGrid& after,
                     std::vector<std::pair<uint64_t, TilePtr>>& old_tiles,
                     std::vector<std::pair<uint64_t, TilePtr>>& new_tiles) {
    std::unordered_set<uint64_t> keys;
    CollectTileKeys(before, keys);
    CollectTileKeys(after, keys);
    for (uint64_t k : keys) {
        old_tiles.emplace_back(k, before.SharedTile(k));
        new_tiles.emplace_back(k, after.SharedTile(k));
    }
}

// Um item de histórico por camada: ladrilhos de antes e de depois, com os da máscara e da umidade.
[[nodiscard]] HistoryItem BuildMoveItem(const MovedLayer& moved, const Layer& layer,
                                        std::unordered_set<uint64_t>& dirty_keys) {
    HistoryItem item;
    item.type = HistoryType::TileChange;
    item.description = kMoveDescription;
    item.layer_id = moved.id;

    std::unordered_set<uint64_t> keys;
    CollectTileKeys(moved.orig_grid, keys);
    CollectTileKeys(layer.Grid(), keys);
    for (uint64_t k : keys) {
        item.old_tiles.emplace_back(k, moved.orig_grid.SharedTile(k));
        item.new_tiles.emplace_back(k, layer.Grid().SharedTile(k));
    }
    if (moved.has_mask) {
        AppendGridTiles(moved.orig_mask_grid, layer.MaskGrid(), item.old_mask_tiles, item.new_mask_tiles);
    }
    AppendGridTiles(moved.orig_wet_grid, layer.WetGrid(), item.old_wet_tiles, item.new_wet_tiles);
    dirty_keys.insert(keys.begin(), keys.end());
    return item;
}

// Linework: o arraste só deslocou os pixels; aqui os nós andam de verdade e o passo guarda os traços.
[[nodiscard]] HistoryItem BuildLineworkMoveItem(const MovedLayer& moved, Layer& layer, const RectI& paint_limits,
                                                int32_t dx, int32_t dy, std::unordered_set<uint64_t>& dirty_keys) {
    const Vec2 offset(dx, dy);
    CollectTileKeys(moved.orig_grid, dirty_keys);
    CollectTileKeys(layer.Grid(), dirty_keys);
    LineworkChangeLog log = MapLineworkStrokes(layer, AllStrokeIds(*layer.Linework()), [offset](ControlNode& node) {
        node.position = node.position + offset;
    }, paint_limits);
    CollectTileKeys(layer.Grid(), dirty_keys);
    if (moved.continued_linework) {
        log.ContinueFrom(*moved.continued_linework);
    }
    HistoryItem item;
    item.type = HistoryType::LineworkChange;
    item.description = kMoveDescription;
    item.layer_id = moved.id;
    item.linework_change = std::make_shared<LineworkChangeLog>(std::move(log));
    if (moved.has_mask) {
        AppendGridTiles(moved.orig_mask_grid, layer.MaskGrid(), item.old_mask_tiles, item.new_mask_tiles);
    }
    return item;
}

} // namespace

void CollectTileKeys(const SparseGrid& grid, std::unordered_set<uint64_t>& keys) {
    for (const auto& [k, _] : grid.Tiles()) {
        keys.insert(k);
    }
}

HistoryItem BuildMoveStep(const MovedLayer& moved, Layer& layer, const RectI& paint_limits, int32_t dx,
                          int32_t dy, std::unordered_set<uint64_t>& dirty_keys) {
    return layer.Linework() ? BuildLineworkMoveItem(moved, layer, paint_limits, dx, dy, dirty_keys)
                            : BuildMoveItem(moved, layer, dirty_keys);
}

} // namespace Draw
