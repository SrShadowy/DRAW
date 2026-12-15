#include "canvas_snapshot.hpp"
#include <algorithm>

namespace Draw {

namespace {

constexpr uint64_t kStampPrime = 1099511628211ull;   // primo do FNV-1a de 64 bits

[[nodiscard]] uint64_t MixStamp(uint64_t stamp, uint64_t value) noexcept {
    return (stamp ^ value) * kStampPrime;
}

// Soma, e não encadeamento: a ordem de visita do unordered_map não pode mudar o carimbo.
[[nodiscard]] uint64_t GridStamp(const SparseGrid& grid) noexcept {
    uint64_t sum = grid.ActiveTileCount();
    for (const auto& [key, tile] : grid.Tiles()) {
        if (tile) {
            sum += MixStamp(key, tile->Revision());
        }
    }
    return sum;
}

} // namespace

uint64_t CanvasChangeStamp(const Canvas& canvas) noexcept {
    uint64_t stamp = MixStamp(canvas.ModificationCount(), canvas.LayerCount());
    stamp = MixStamp(stamp, static_cast<uint64_t>(canvas.Width()));
    stamp = MixStamp(stamp, static_cast<uint64_t>(canvas.Height()));
    stamp = MixStamp(stamp, canvas.GetSelection().Revision());
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (!layer) {
            continue;
        }
        stamp = MixStamp(stamp, static_cast<uint64_t>(layer->Id()));
        stamp = MixStamp(stamp, layer->Revision());
        stamp = MixStamp(stamp, GridStamp(layer->Grid()));
        stamp = MixStamp(stamp, GridStamp(layer->MaskGrid()));
    }
    return stamp;
}

namespace {

CanvasPtr CopyCanvas(const Canvas& src, bool share_tiles);

} // namespace

CanvasPtr DeepCopyCanvas(const Canvas& src) {
    return CopyCanvas(src, false);
}

CanvasPtr ShareCanvasSnapshot(const Canvas& src) {
    return CopyCanvas(src, true);
}

namespace {

CanvasPtr CopyCanvas(const Canvas& src, bool share_tiles) {
    auto copy = std::make_shared<Canvas>(src.Width(), src.Height(), src.DPI());
    copy->SetPaperColor(src.PaperColor());
    copy->SetModified(src.IsModified());
    copy->ClearLayers();   // o construtor cria "Camada 1"; o snapshot replica a lista real

    int max_layer_id = 0;
    for (size_t i = 0; i < src.LayerCount(); ++i) {
        const Layer* layer = src.GetLayer(i);
        if (!layer) {
            continue;
        }
        copy->InsertLayer(copy->LayerCount(), share_tiles ? layer->CloneSharingTiles() : layer->Clone());
        max_layer_id = std::max(max_layer_id, layer->Id());
    }
    copy->EnsureNextLayerIdGreaterThan(max_layer_id);
    copy->GetSelection() = src.GetSelection();
    copy->RebuildIdIndexMap();
    if (src.ActiveLayerIndex() < copy->LayerCount()) {
        copy->SetActiveLayerIndex(src.ActiveLayerIndex());
    }
    return copy;
}

} // namespace

} // namespace Draw
