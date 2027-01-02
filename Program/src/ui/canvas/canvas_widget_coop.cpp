// CanvasWidget — o que vai para a sala do Draw Coop: permissão da camada ativa e envio dos ladrilhos
// alterados (um gesto em várias camadas vai como um gesto só, F39d). Separado de
// canvas_widget_commands.cpp (teto G5).
#include "canvas_widget.hpp"
#include "../../net/coop_plane.hpp"
#include "../common/ui_text.hpp"
#include <algorithm>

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
    if (!active || !active->TakesPaint()) {
        return !CoopBlocksEdit(UiText::tr("Esta ferramenta na camada atual"));
    }
    return !coop_hooks_.allow_stroke || coop_hooks_.allow_stroke(active->Id());
}

bool CanvasWidget::CoopCanMoveActive() const {
    const Layer* active = canvas_ ? canvas_->ActiveLayer() : nullptr;
    if (!CoopInSession() || !active || !active->IsLinework()) {
        return CoopCanEditActive();
    }
    return !coop_hooks_.allow_stroke || coop_hooks_.allow_stroke(active->Id());
}

void CanvasWidget::CoopSubmitLineworkOfLastStep() const {
    const auto& steps = History().UndoItems();
    if (!CoopInSession() || !coop_hooks_.linework_changed || steps.empty()) {
        return;
    }
    const auto send = [this](const HistoryItem& item) {
        if (item.linework_change) {
            coop_hooks_.linework_changed(item.layer_id, *item.linework_change);
        }
    };
    const HistoryItem& last = steps.back();
    send(last);
    if (last.parts) {
        std::for_each(last.parts->begin(), last.parts->end(), send);
    }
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
    for (const auto& [layer_id, old_tiles] : tx.CapturedMaskTiles()) {   // F25
        sent = CoopSubmitTiles(Coop::MaskPlaneOf(layer_id), old_tiles, sent) || sent;
    }
}

bool CanvasWidget::CoopSubmitTiles(int plane, const std::unordered_map<uint64_t, TilePtr>& old_tiles,
                                   bool join_previous) const {
    Layer* layer = canvas_ ? Coop::FindPlaneLayer(*canvas_, plane) : nullptr;
    if (!layer || !CoopInSession() || !coop_hooks_.submit_delta) {
        return false;
    }
    if (Coop::IsMaskPlane(plane) && !layer->HasMask()) {
        layer->MaskGrid().Clear();   // outro participante a tirou no meio do gesto: não há o que mandar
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
            Coop::PlaneGrid(*layer, plane).RemoveTile(tx, ty);
            continue;
        }
        coords.emplace_back(tx, ty);
        inside.emplace(key, tile);
    }
    if (coords.empty()) {
        return false;
    }
    coop_hooks_.submit_delta(plane, coords, inside, join_previous);
    return true;
}

void CanvasWidget::CoopSubmitMoves(const Coop::MoveBase& before, Coop::PlaneMove move) const {
    if (!CoopInSession() || !coop_hooks_.submit_move) {
        return;
    }
    const Coop::MoveSent result = coop_hooks_.submit_move(before, move);
    bool sent = result.any;
    for (const auto& [plane, grid] : before.planes) {
        if (std::find(result.as_tiles.begin(), result.as_tiles.end(), plane) != result.as_tiles.end()) {
            sent = CoopSubmitMove(plane, grid, sent) || sent;
        }
    }
}

bool CanvasWidget::CoopSubmitMove(int plane, const SparseGrid& before, bool join_previous) const {
    const Layer* layer = canvas_ ? Coop::FindPlaneLayer(std::as_const(*canvas_), plane) : nullptr;
    if (!layer) {
        return false;
    }
    std::unordered_map<uint64_t, TilePtr> old_tiles;
    for (const auto& [key, tile] : before.Tiles()) {
        old_tiles.emplace(key, tile);
    }
    for (const auto& [key, tile] : Coop::PlaneGrid(*layer, plane).Tiles()) {
        old_tiles.emplace(key, nullptr);   // posicoes novas; as que ja existiam ficam como estavam
    }
    return CoopSubmitTiles(plane, old_tiles, join_previous);
}

} // namespace Draw
