// CoopController — a máscara da camada na sala (F25): o que o painel e o colar mudam nela vai ao Host
// como delta do plano dela (coop_plane.hpp), com o estado (criada, tirada, ligada) no mesmo quadro.
#include "coop_controller.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/history/history_manager.hpp"
#include "../../net/coop_plane.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../main_window/startmain.h"
#include <utility>

namespace Draw {

namespace {

struct TileEdit {
    Coop::TileList tiles;
    Coop::OldTiles old_tiles;
};

// O Host recusa o pedido inteiro se houver um ladrilho fora da folha.
bool InsideCanvas(const Canvas& canvas, uint64_t key) {
    const int32_t left = SparseGrid::KeyToTileX(key) * Tile::SIZE;
    const int32_t top = SparseGrid::KeyToTileY(key) * Tile::SIZE;
    return left >= 0 && top >= 0 && left < canvas.Width() && top < canvas.Height();
}

void AddTile(TileEdit& edit, uint64_t key, TilePtr before) {
    edit.tiles.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
    edit.old_tiles.emplace(key, std::move(before));
}

// O passo do histórico guarda o que mudou; o que ele não diz está como a camada está agora.
Coop::MaskChange ChangeOf(const HistoryItem& step, const Layer& layer) {
    if (!step.mask_toggle && !step.mask_active) {
        return {};
    }
    const auto state = [](bool has, bool active) {
        if (!has) {
            return Coop::MaskState::None;
        }
        return active ? Coop::MaskState::On : Coop::MaskState::Off;
    };
    const HistoryItem::MaskToggle has = step.mask_toggle.value_or(HistoryItem::MaskToggle{true, true});
    const HistoryItem::MaskToggle active =
        step.mask_active.value_or(HistoryItem::MaskToggle{layer.IsMaskActive(), layer.IsMaskActive()});
    return {state(has.before, active.before), state(has.after, active.after)};
}

} // namespace

void CoopController::SubmitMaskEdit(const HistoryItem& step) {
    const Layer* layer = session_canvas_ ? session_canvas_->FindLayerById(step.layer_id) : nullptr;
    if (!session_ || !joined_ || !layer) {
        return;
    }
    // Cópias: enviar pode refazer as listas do painel, e o histórico não é nosso.
    const int layer_id = step.layer_id;
    const std::string name = step.description;
    const Coop::OldTiles pixels(step.old_tiles.begin(), step.old_tiles.end());
    TileEdit mask;
    for (const auto& [key, tile] : step.old_mask_tiles) {
        if (InsideCanvas(*session_canvas_, key)) {
            AddTile(mask, key, tile);
        }
    }
    const Coop::MaskChange change = ChangeOf(step, *layer);
    // Aplicar mexe nos dois planos: os pixels primeiro, e um Ctrl+Z desfaz os dois.
    const bool sent_pixels = window_.GetCanvasWidget()->CoopSubmitTiles(layer_id, pixels);
    session_->NameNextEdit(name);
    session_->SubmitDelta(Coop::MaskPlaneOf(layer_id), mask.tiles, mask.old_tiles, sent_pixels, change);
}

void CoopController::FillPastedMask(const Layer& content, Layer& layer) {
    const Coop::MaskState state = Coop::MaskStateOf(content);
    Coop::ApplyMaskState(layer, state);
    TileEdit mask;
    for (const auto& [key, tile] : content.MaskGrid().Tiles()) {
        if (!tile || !InsideCanvas(*session_canvas_, key)) {
            continue;
        }
        *layer.MaskGrid().GetOrCreateTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key)) = *tile;
        AddTile(mask, key, nullptr);
    }
    session_->SubmitDelta(Coop::MaskPlaneOf(layer.Id()), mask.tiles, mask.old_tiles, true,
                          {Coop::MaskState::None, state});
}

} // namespace Draw
