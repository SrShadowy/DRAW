#include "layer_tree.hpp"
#include <algorithm>
#include <array>

namespace Draw {

namespace {

// Pastas acima de uma camada, da mais próxima para a raiz. Para na raiz, numa pasta que não existe,
// numa pasta já visitada (ciclo) ou no teto de profundidade.
class FolderChain {
public:
    FolderChain(const Canvas& canvas, const Layer& layer) noexcept {
        int folder_id = layer.ParentFolderId();
        while (folder_id != 0 && count_ < kMaxFolderDepth) {
            const Layer* folder = canvas.FindLayerById(folder_id);
            if (!folder || Contains(folder)) {
                break;
            }
            folders_[static_cast<size_t>(count_++)] = folder;
            folder_id = folder->ParentFolderId();
        }
    }

    [[nodiscard]] const Layer* const* begin() const noexcept { return folders_.data(); }
    [[nodiscard]] const Layer* const* end() const noexcept { return folders_.data() + count_; }

private:
    [[nodiscard]] bool Contains(const Layer* folder) const noexcept {
        return std::find(begin(), end(), folder) != end();
    }

    std::array<const Layer*, kMaxFolderDepth> folders_{};
    int count_ = 0;
};

[[nodiscard]] bool ContainsId(const std::vector<int>& ids, int id) noexcept {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

} // namespace

EffectiveLayerState ResolveEffectiveLayerState(const Canvas& canvas, const Layer& layer) noexcept {
    EffectiveLayerState state;
    state.visible = layer.IsVisible();
    state.opacity = layer.Opacity();
    if (layer.ParentFolderId() == 0) {
        return state;   // camada na raiz: o caso comum não percorre nada
    }
    for (const Layer* folder : FolderChain(canvas, layer)) {
        state.visible = state.visible && folder->IsVisible();
        state.opacity *= folder->Opacity();
    }
    return state;
}

EffectiveLayerState ResolveCompositeLayerState(const Canvas& canvas, const Layer& layer) noexcept {
    EffectiveLayerState state;
    state.visible = layer.IsVisible();
    state.opacity = layer.Opacity();
    if (layer.ParentFolderId() == 0) {
        return state;
    }
    bool inside_isolated = false;
    for (const Layer* folder : FolderChain(canvas, layer)) {
        state.visible = state.visible && folder->IsVisible();
        inside_isolated = inside_isolated || folder->IsolatesContent();
        state.opacity *= inside_isolated ? 1.0f : folder->Opacity();
    }
    return state;
}

const Layer* NearestComposedFolder(const Canvas& canvas, const Layer& layer) noexcept {
    if (layer.ParentFolderId() == 0) {
        return nullptr;
    }
    for (const Layer* folder : FolderChain(canvas, layer)) {
        if (folder->ComposesApart()) {
            return folder;
        }
    }
    return nullptr;
}

std::vector<const Layer*> MaskingFolders(const Canvas& canvas, const Layer& layer) {
    std::vector<const Layer*> masking;
    if (layer.ParentFolderId() == 0) {
        return masking;
    }
    for (const Layer* folder : FolderChain(canvas, layer)) {
        if (folder->ComposesApart()) {
            break;
        }
        if (folder->MaskHides()) {
            masking.push_back(folder);
        }
    }
    return masking;
}

bool IsLayerEffectivelyVisible(const Canvas& canvas, const Layer& layer) noexcept {
    return ResolveEffectiveLayerState(canvas, layer).visible;
}

bool IsLayerLocked(const Canvas& canvas, const Layer& layer) noexcept {
    if (layer.IsLocked() || layer.ParentFolderId() == 0) {
        return layer.IsLocked();
    }
    const FolderChain folders(canvas, layer);
    return std::any_of(folders.begin(), folders.end(), [](const Layer* folder) { return folder->IsLocked(); });
}

bool IsInsideFolder(const Canvas& canvas, const Layer& layer, int folder_id) noexcept {
    if (folder_id == 0) {
        return false;
    }
    for (const Layer* folder : FolderChain(canvas, layer)) {
        if (folder->Id() == folder_id) {
            return true;
        }
    }
    return false;
}

std::vector<int> CollectGestureTargets(const Canvas& canvas, const std::vector<int>& selected_ids) {
    std::vector<int> roots = selected_ids;
    if (const Layer* active = canvas.ActiveLayer()) {
        roots.push_back(active->Id());
    }

    std::vector<int> targets;
    for (size_t index = 0; index < canvas.LayerCount(); ++index) {
        const Layer* layer = canvas.GetLayer(index);
        // Pasta só entra pela máscara dela, que acompanha o que está dentro.
        const bool has_plane = layer && (layer->Type() == LayerType::Raster || layer->IsLinework() ||
                                         (layer->Type() == LayerType::Folder && layer->HasMask()));
        if (!has_plane || IsLayerLocked(canvas, *layer)) {
            continue;
        }
        bool reached = ContainsId(roots, layer->Id());
        for (const Layer* folder : FolderChain(canvas, *layer)) {
            reached = reached || ContainsId(roots, folder->Id());
        }
        if (reached) {
            targets.push_back(layer->Id());
        }
    }
    return targets;
}

std::vector<int> CollectVisibleRasterTargets(const Canvas& canvas) {
    std::vector<int> targets;
    for (size_t index = 0; index < canvas.LayerCount(); ++index) {
        const Layer* layer = canvas.GetLayer(index);
        if (!layer || layer->Type() != LayerType::Raster) {
            continue;
        }
        if (!IsLayerLocked(canvas, *layer) && IsLayerEffectivelyVisible(canvas, *layer)) {
            targets.push_back(layer->Id());
        }
    }
    return targets;
}

} // namespace Draw
