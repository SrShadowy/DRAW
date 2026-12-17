// CanvasWidget — o que vai para a sala do Draw Coop: permissão da camada ativa e envio dos ladrilhos
// alterados (um gesto em várias camadas vai como um gesto só, F39d). Separado de
// canvas_widget_commands.cpp (teto G5).
#include "canvas_widget.hpp"

namespace Draw {

const std::unordered_map<uint64_t, TilePtr>& CanvasWidget::LiveStrokeOldTiles() const noexcept {
    const auto* mirrored = CanvasSymmetryHandler::RoomOldTiles(*this);
    return mirrored ? *mirrored : brush_engine_.StrokeOldTiles();
}

StrokeCopies CanvasWidget::LiveStrokeCopies() const {
    return CanvasSymmetryHandler::RoomCopies(*this);
}

bool CanvasWidget::CoopCanEditActive() const {
    if (!CoopInSession()) {
        return true;
    }
    const Layer* active = canvas_ ? canvas_->ActiveLayer() : nullptr;
    if (!active || active->Type() != LayerType::Raster || active->IsLinework()) {
        return !CoopBlocksEdit("Esta ferramenta na camada atual");
    }
    return !coop_hooks_.allow_stroke || coop_hooks_.allow_stroke(active->Id());
}

void CanvasWidget::CoopPasteLayer(const std::shared_ptr<Layer>& content) const {
    if (coop_hooks_.paste_layer) {
        coop_hooks_.paste_layer(content);
    }
}

void CanvasWidget::CoopSubmitTransaction(const DocumentTransaction& tx) const {
    // F39d: várias camadas na mesma transação = um gesto só (um Ctrl+Z na sala).
    bool sent = false;
    for (const auto& [layer_id, old_tiles] : tx.CapturedTiles()) {
        sent = CoopSubmitTiles(layer_id, old_tiles, sent) || sent;
    }
}

bool CanvasWidget::CoopSubmitTiles(int layer_id, const std::unordered_map<uint64_t, TilePtr>& old_tiles,
                                   bool join_previous) const {
    Layer* layer = canvas_ ? canvas_->FindLayerById(layer_id) : nullptr;
    if (!layer || !CoopInSession() || !coop_hooks_.submit_delta) {
        return false;
    }
    const int32_t cols = (canvas_->Width() + Tile::SIZE - 1) / Tile::SIZE;
    const int32_t rows = (canvas_->Height() + Tile::SIZE - 1) / Tile::SIZE;
    std::vector<std::pair<int32_t, int32_t>> coords;
    std::unordered_map<uint64_t, TilePtr> inside;
    coords.reserve(old_tiles.size());
    for (const auto& [key, tile] : old_tiles) {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        if (tx < 0 || ty < 0 || tx >= cols || ty >= rows) {
            layer->Grid().RemoveTile(tx, ty);
            continue;
        }
        coords.emplace_back(tx, ty);
        inside.emplace(key, tile);
    }
    if (coords.empty()) {
        return false;
    }
    coop_hooks_.submit_delta(layer_id, coords, inside, join_previous);
    return true;
}

void CanvasWidget::CoopSubmitMoves(const std::vector<std::pair<int, SparseGrid>>& before) const {
    bool sent = false;
    for (const auto& [layer_id, grid] : before) {
        sent = CoopSubmitMove(layer_id, grid, sent) || sent;
    }
}

bool CanvasWidget::CoopSubmitMove(int layer_id, const SparseGrid& before, bool join_previous) const {
    const Layer* layer = canvas_ ? canvas_->FindLayerById(layer_id) : nullptr;
    if (!layer) {
        return false;
    }
    std::unordered_map<uint64_t, TilePtr> old_tiles;
    for (const auto& [key, tile] : before.Tiles()) {
        old_tiles.emplace(key, std::make_shared<Tile>(*tile));
    }
    for (const auto& [key, tile] : layer->Grid().Tiles()) {
        old_tiles.emplace(key, nullptr);   // posicoes novas; as que ja existiam ficam como estavam
    }
    return CoopSubmitTiles(layer_id, old_tiles, join_previous);
}

bool CanvasWidget::CoopCanMoveActive() const {
    if (!CoopCanEditActive()) {
        return false;
    }
    const Layer* active = canvas_ ? canvas_->ActiveLayer() : nullptr;
    // A mascara nao trafega: mover so a pintura deixaria os participantes diferentes.
    return !CoopInSession() || !active || !active->HasMask() || !CoopBlocksEdit("Mover camada com máscara");
}

} // namespace Draw
