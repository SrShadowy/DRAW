#include "layer_arrangement.hpp"
#include "layer_tree.hpp"
#include <algorithm>

namespace Draw {

namespace {

bool Contains(const std::vector<int>& ids, int id) noexcept {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

// A pilha separada no que se move (com o que as pastas têm dentro) e no que fica.
struct SplitStack {
    std::vector<int> moving;
    std::vector<int> staying;
};

bool IsInsideAny(const Canvas& canvas, const Layer& layer, const std::vector<int>& ids) noexcept {
    return std::any_of(ids.begin(), ids.end(), [&](int id) { return IsInsideFolder(canvas, layer, id); });
}

SplitStack Split(const Canvas& canvas, const std::vector<int>& layer_ids) {
    SplitStack split;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer& layer = *canvas.GetLayer(i);
        const bool moves = Contains(layer_ids, layer.Id()) || IsInsideAny(canvas, layer, layer_ids);
        (moves ? split.moving : split.staying).push_back(layer.Id());
    }
    return split;
}

// Põe o que se move antes da posição `at` do que fica.
bool Join(Canvas& canvas, const SplitStack& split, size_t at) {
    std::vector<int> order = split.staying;
    order.insert(order.begin() + static_cast<std::ptrdiff_t>(at), split.moving.begin(), split.moving.end());
    return canvas.SetLayerOrder(order) == Status::Success;
}

} // namespace

LayerArrangement CaptureArrangement(const Canvas& canvas) {
    LayerArrangement places;
    places.reserve(canvas.LayerCount());
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer& layer = *canvas.GetLayer(i);
        places.push_back({layer.Id(), layer.ParentFolderId()});
    }
    return places;
}

void ApplyArrangement(Canvas& canvas, const LayerArrangement& arrangement) {
    std::vector<int> order;
    order.reserve(arrangement.size());
    for (const LayerPlace& place : arrangement) {
        order.push_back(place.layer_id);
    }
    if (canvas.SetLayerOrder(order) != Status::Success) {
        return;
    }
    for (const LayerPlace& place : arrangement) {
        canvas.FindLayerById(place.layer_id)->SetParentFolderId(place.parent_id);
    }
}

bool MoveLayersTo(Canvas& canvas, const std::vector<int>& layer_ids, const LayerDrop& drop) {
    const SplitStack split = Split(canvas, layer_ids);
    if (split.moving.empty() || Contains(split.moving, drop.parent_id)) {
        return false;
    }
    const LayerArrangement before = CaptureArrangement(canvas);
    // Conta o que fica abaixo do destino: vale também com o destino colado na própria camada.
    const int limit = drop.below ? drop.anchor_idx : drop.anchor_idx + 1;
    const auto stays_below = [&](int id) { return canvas.FindLayerIndexById(id) < limit; };
    const auto at = std::count_if(split.staying.begin(), split.staying.end(), stays_below);
    for (const int id : layer_ids) {
        Layer* layer = canvas.FindLayerById(id);
        if (layer && !IsInsideAny(canvas, *layer, layer_ids)) {   // o de dentro segue na pasta dele
            layer->SetParentFolderId(drop.parent_id);
        }
    }
    return Join(canvas, split, static_cast<size_t>(at)) && CaptureArrangement(canvas) != before;
}

bool StepLayer(Canvas& canvas, int layer_id, bool up) {
    const SplitStack split = Split(canvas, {layer_id});
    if (split.moving.empty()) {
        return false;
    }
    const int top = canvas.FindLayerIndexById(split.moving.back());
    const auto below = std::count_if(split.staying.begin(), split.staying.end(),
                                     [&](int id) { return canvas.FindLayerIndexById(id) < top; });
    const auto at = below + (up ? 1 : -1);
    if (at < 0 || at > static_cast<std::ptrdiff_t>(split.staying.size())) {
        return false;
    }
    return Join(canvas, split, static_cast<size_t>(at));
}

} // namespace Draw
