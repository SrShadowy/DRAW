#include "wet_paint_dry.hpp"
#include "../history/document_transaction.hpp"
#include "../base/ui_text_mark.hpp"

#include <vector>

namespace Draw {

namespace {

std::vector<Layer*> TargetLayers(Canvas& canvas, int layer_id) {
    std::vector<Layer*> layers;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        Layer* layer = canvas.GetLayer(i);
        const bool wanted = layer_id == kDryAllLayers || (layer && layer->Id() == layer_id);
        if (wanted && layer && layer->WetGrid().ActiveTileCount() > 0) {
            layers.push_back(layer);
        }
    }
    return layers;
}

bool GridHasWetCell(const SparseGrid& grid, uint32_t now) {
    bool wet = false;
    grid.ForEachTileConst([&](int32_t /*tx*/, int32_t /*ty*/, const Tile& tile) {
        const Color32* data = tile.Data();
        for (size_t i = 0; i < Tile::PIXEL_COUNT && !wet; ++i) {
            wet = IsWetCell(data[i], now);
        }
    });
    return wet;
}

} // namespace

bool DryWetPaint(Canvas& canvas, HistoryManager& history, int layer_id) {
    const std::vector<Layer*> layers = TargetLayers(canvas, layer_id);
    if (layers.empty()) {
        return false;
    }
    DocumentTransaction tx(canvas, history, DRAW_UI_TEXT("Draw::UiText", "Secar Tinta"));
    for (Layer* layer : layers) {
        for (const auto& [key, tile] : layer->WetGrid().Tiles()) {
            tx.TouchWetTile(layer->Id(), key);
        }
        layer->WetGrid().Clear();
    }
    tx.Commit();
    return true;
}

bool HasWetPaint(const Canvas& canvas, int layer_id) {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        const bool wanted = layer && (layer_id == kDryAllLayers || layer->Id() == layer_id);
        if (wanted && GridHasWetCell(layer->WetGrid(), canvas.WetClock())) {
            return true;
        }
    }
    return false;
}

} // namespace Draw
