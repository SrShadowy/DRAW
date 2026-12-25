#include "layer_drop_target.hpp"
#include "../../core/layers/layer_tree.hpp"

namespace Draw {

namespace {

constexpr double kTopEdge = 0.25;      // pasta: acima disto é ao lado dela, por cima
constexpr double kBottomEdge = 0.75;   // abaixo disto é a borda de baixo
constexpr double kMiddle = 0.5;

// A camada mais de baixo da pasta (ela mesma, se vazia): soltar abaixo dela é sair da pasta.
int LowestInside(const Canvas& canvas, int folder_idx) {
    const int folder_id = canvas.GetLayer(folder_idx)->Id();
    for (int i = 0; i < folder_idx; ++i) {
        if (IsInsideFolder(canvas, *canvas.GetLayer(i), folder_id)) {
            return i;
        }
    }
    return folder_idx;
}

} // namespace

LayerDrop ResolveLayerDrop(const Canvas& canvas, int layer_idx, int next_idx, double part) {
    const Layer* layer = canvas.GetLayer(static_cast<size_t>(layer_idx));
    if (!layer) {
        return DropUnderEverything();
    }
    const Layer* next = next_idx >= 0 ? canvas.GetLayer(static_cast<size_t>(next_idx)) : nullptr;
    const int next_parent = next ? next->ParentFolderId() : 0;
    const int parent = layer->ParentFolderId();
    if (layer->Type() == LayerType::Folder) {
        if (part < kTopEdge) {
            return {layer_idx, false, parent};
        }
        const bool shows_inside = next && next_parent == layer->Id();
        if (part >= kBottomEdge && !shows_inside) {
            return {LowestInside(canvas, layer_idx), true, parent};
        }
        return {layer_idx, true, layer->Id()};
    }
    if (part < kMiddle) {
        return {layer_idx, false, parent};
    }
    const bool last_of_folder = parent != 0 && next_parent != parent;
    return {layer_idx, true, last_of_folder && part >= kBottomEdge ? next_parent : parent};
}

LayerDrop DropUnderEverything() noexcept { return {0, true, 0}; }

bool DropsIntoFolder(const Canvas& canvas, const LayerDrop& drop) noexcept {
    const Layer* anchor = canvas.GetLayer(static_cast<size_t>(drop.anchor_idx));
    return anchor && drop.below && drop.parent_id == anchor->Id();
}

int DropIndentPx(const Canvas& canvas, int parent_id) noexcept {
    int depth = 0;
    for (const Layer* folder = canvas.FindLayerById(parent_id); folder && depth < kMaxIndentedFolders; ++depth) {
        folder = canvas.FindLayerById(folder->ParentFolderId());
    }
    return depth * kFolderIndentPx;
}

} // namespace Draw
