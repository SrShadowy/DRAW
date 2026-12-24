#include "layer_merge.hpp"
#include "renderer.hpp"
#include "../core/layers/layer_tree.hpp"
#include <algorithm>
#include <memory>
#include <set>
#include <utility>
#include <vector>

namespace Draw {

namespace {

constexpr size_t kMinLayersToMerge = 2;

[[nodiscard]] bool IsShown(const Canvas& canvas, const Layer& layer) noexcept {
    return layer.Type() != LayerType::Folder && IsLayerEffectivelyVisible(canvas, layer);
}

// Camadas que entram na imagem (as que aparecem), pelo id.
[[nodiscard]] std::vector<int> ShownLayerIds(const Canvas& canvas) {
    std::vector<int> ids;
    for (size_t index = 0; index < canvas.LayerCount(); ++index) {
        const Layer* layer = canvas.GetLayer(index);
        if (layer && IsShown(canvas, *layer)) {
            ids.push_back(layer->Id());
        }
    }
    return ids;
}

// Compõe as camadas à mostra, ladrilho a ladrilho, pelo compositor do canvas (I6), para dentro de
// `merged`. Só percorre os ladrilhos em que alguma camada tem conteúdo.
void ComposeInto(const Canvas& canvas, const std::vector<int>& shown_ids, Layer& merged) {
    std::set<uint64_t> keys;
    for (int id : shown_ids) {
        for (const auto& [key, tile] : canvas.FindLayerById(id)->Grid().Tiles()) {
            keys.insert(key);
        }
    }
    const LayerFilter everything = [](const Layer&) { return true; };
    std::vector<TileRef> refs;
    std::vector<Color32> composed(Tile::PIXEL_COUNT);
    for (uint64_t key : keys) {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        if (!Renderer::ComposeTileStraight(canvas, tx, ty, everything, refs, composed.data())) {
            continue;
        }
        Tile* tile = merged.Grid().GetOrCreateTile(tx, ty);
        std::copy(composed.begin(), composed.end(), tile->Data());
        tile->MarkDirty();
    }
    merged.Grid().PruneEmptyTiles();
}

void RemoveLayerAt(Canvas& canvas, HistoryManager* history, size_t index) {
    const LayerPtr layer = canvas.GetLayerPtr(index);
    if (canvas.RemoveLayer(index) == Status::Success && history) {
        history->RecordRemoveLayer(index, layer);
    }
}

[[nodiscard]] bool HasChildren(const Canvas& canvas, int folder_id) noexcept {
    for (size_t index = 0; index < canvas.LayerCount(); ++index) {
        if (canvas.GetLayer(index)->ParentFolderId() == folder_id) {
            return true;
        }
    }
    return false;
}

// Tira as camadas que saem, de cima para baixo. `merged_id` nunca sai.
void RemoveSources(Canvas& canvas, HistoryManager* history, const std::vector<int>& shown_ids,
                   MergeScope scope, int merged_id) {
    for (size_t index = canvas.LayerCount(); index-- > 0;) {
        const Layer* layer = canvas.GetLayer(index);
        if (layer->Id() == merged_id || layer->Type() == LayerType::Folder) {
            continue;
        }
        const bool was_shown = std::find(shown_ids.begin(), shown_ids.end(), layer->Id()) != shown_ids.end();
        if (was_shown || scope == MergeScope::Flatten) {
            RemoveLayerAt(canvas, history, index);
        }
    }
}

// Pastas que tinham alguma coisa dentro antes da operação.
[[nodiscard]] std::vector<int> FoldersWithChildren(const Canvas& canvas) {
    std::vector<int> ids;
    for (size_t index = 0; index < canvas.LayerCount(); ++index) {
        const Layer* layer = canvas.GetLayer(index);
        if (layer->Type() == LayerType::Folder && HasChildren(canvas, layer->Id())) {
            ids.push_back(layer->Id());
        }
    }
    return ids;
}

// Tira as pastas que a operação esvaziou: as de `emptied_candidates` que ficaram sem nada dentro
// (pasta que já estava vazia antes fica, é do usuário). Repete até não sobrar nenhuma: tirar uma
// pasta pode esvaziar a que a continha.
void RemoveEmptiedFolders(Canvas& canvas, HistoryManager* history, const std::vector<int>& emptied_candidates) {
    bool removed = true;
    while (removed) {
        removed = false;
        for (size_t index = canvas.LayerCount(); index-- > 0;) {
            const Layer* layer = canvas.GetLayer(index);
            const bool candidate = layer->Type() == LayerType::Folder &&
                                   std::find(emptied_candidates.begin(), emptied_candidates.end(), layer->Id()) !=
                                       emptied_candidates.end();
            if (candidate && !HasChildren(canvas, layer->Id())) {
                RemoveLayerAt(canvas, history, index);
                removed = true;
            }
        }
    }
}

// Ao achatar não sobra pasta nenhuma (as camadas de dentro já saíram todas).
void RemoveAllFolders(Canvas& canvas, HistoryManager* history) {
    for (size_t index = canvas.LayerCount(); index-- > 0;) {
        if (canvas.GetLayer(index)->Type() == LayerType::Folder) {
            RemoveLayerAt(canvas, history, index);
        }
    }
}

} // namespace

bool MergeLayers(Canvas& canvas, HistoryManager* history, MergeScope scope) {
    const std::vector<int> shown_ids = ShownLayerIds(canvas);
    const bool flatten = (scope == MergeScope::Flatten);
    const bool anything_to_discard = flatten && canvas.LayerCount() > shown_ids.size();
    if (shown_ids.empty() || (shown_ids.size() < kMinLayersToMerge && !anything_to_discard)) {
        return false;
    }

    const std::vector<int> folders_in_use = FoldersWithChildren(canvas);
    auto merged = std::make_shared<Layer>(
        TranslateUiText("Draw::UiText", flatten ? kFlattenedLayerName : kMergedLayerName), LayerType::Raster);
    merged->SetId(canvas.NextLayerId());
    ComposeInto(canvas, shown_ids, *merged);

    // A camada nova entra primeiro e no topo: o documento nunca fica sem camada e os índices das
    // que saem não mudam por causa dela.
    if (history) {
        history->BeginBatch();
    }
    const size_t top = canvas.LayerCount();
    canvas.InsertLayer(top, merged);
    if (history) {
        history->RecordAddLayer(top, merged);
    }
    RemoveSources(canvas, history, shown_ids, scope, merged->Id());
    if (flatten) {
        RemoveAllFolders(canvas, history);
    } else {
        RemoveEmptiedFolders(canvas, history, folders_in_use);
    }
    canvas.SetActiveLayerIndex(static_cast<size_t>(canvas.FindLayerIndexById(merged->Id())));
    canvas.SetModified(true);
    if (history) {
        history->EndBatch(flatten ? DRAW_UI_TEXT("Draw::UiText", "Achatar Imagem")
                                  : DRAW_UI_TEXT("Draw::UiText", "Mesclar Visíveis"));
    }
    return true;
}

std::vector<int> MergeConsumedLayerIds(const Canvas& canvas, MergeScope scope) {
    std::vector<int> consumed;
    if (scope == MergeScope::Flatten) {
        for (size_t index = 0; index < canvas.LayerCount(); ++index) {
            consumed.push_back(canvas.GetLayer(index)->Id());
        }
        return consumed;
    }
    consumed = ShownLayerIds(canvas);
    const auto is_consumed = [&consumed](int id) {
        return std::find(consumed.begin(), consumed.end(), id) != consumed.end();
    };
    // Pasta que tinha algo dentro e ficaria vazia sai também (como em RemoveEmptiedFolders).
    const std::vector<int> folders = FoldersWithChildren(canvas);
    bool added = true;
    while (added) {
        added = false;
        for (const int folder : folders) {
            if (is_consumed(folder)) {
                continue;
            }
            bool all_children_leave = true;
            for (size_t index = 0; index < canvas.LayerCount(); ++index) {
                const Layer* layer = canvas.GetLayer(index);
                if (layer->ParentFolderId() == folder && !is_consumed(layer->Id())) {
                    all_children_leave = false;
                    break;
                }
            }
            if (all_children_leave) {
                consumed.push_back(folder);
                added = true;
            }
        }
    }
    return consumed;
}

} // namespace Draw
