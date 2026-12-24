#include "renderer_layer_ref.hpp"
#include "blend_row.hpp"
#include "blend_row_source.hpp"
#include "scratch_tile.hpp"
#include "../core/layers/layer_tree.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <memory>

// Quais referências entram na pilha de um ladrilho, pasta a pasta. Uma pasta comum só organiza: as
// camadas de dentro misturam direto com o que está embaixo. A pasta que é composta à parte (isolada
// ou com contorno) entra como UMA referência, com o conteúdo composto num buffer transparente.

namespace Draw {

namespace {

// Mistura de revisões para a assinatura do conteúdo de uma pasta (FNV + golden ratio).
constexpr uint32_t kRevisionMixPrime = 16777619u;
constexpr uint32_t kRevisionGolden = 2654435761u;

} // namespace

namespace RendererDetail {

void ComposeContent(const std::vector<TileRef>& content, Color32* out, const TileSpan& span) {
    for (int32_t row = span.y0; row < span.y1; ++row) {
        std::fill_n(out + span.RowStart(row), span.Width(), Color32::Transparent());
    }
    for (const TileRef& inner : content) {
        BlendTileRef(inner, out, span);
    }
}

void BlendTileRef(const TileRef& ref, Color32* accum, const TileSpan& span) {
    if (ref.clipped) {
        BlendClipGroup(ref, accum, span);
        return;
    }
    if (ref.content) {
        ScratchTile composed;
        ComposeContent(*ref.content, composed.Data(), span);
        TileRef flat = ref;
        flat.content = nullptr;
        flat.pixels = composed.Data();
        BlendTileRef(flat, accum, span);
        return;
    }
    if (ref.clip_content) {
        ScratchTile clip;
        ComposeContent(*ref.clip_content, clip.Data(), span);
        TileRef flat = ref;
        flat.clip_content = nullptr;
        flat.clip_pixels = clip.Data();
        BlendTileRef(flat, accum, span);
        return;
    }
    for (int32_t row = span.y0; row < span.y1; ++row) {
        BlendLayerRow(ref, accum, static_cast<size_t>(row) * Tile::SIZE, static_cast<size_t>(span.x0), span.Width());
    }
}

uint32_t MixContentRevision(uint32_t revision, const TileRef& ref) noexcept {
    // A opacidade e o modo entram porque podem vir de uma pasta em volta, sem mexer na camada.
    const uint32_t look = std::bit_cast<uint32_t>(ref.opacity) ^ static_cast<uint32_t>(ref.mode);
    revision = revision * kRevisionMixPrime ^ static_cast<uint32_t>(ref.layer_id) ^ (look * kRevisionGolden);
    return revision * kRevisionMixPrime ^ ref.layer_revision ^ (ref.tile_revision * kRevisionGolden);
}

void AddFolderMasks(const Canvas& canvas, int32_t tx, int32_t ty, const Layer& layer, TileRef& out) {
    std::shared_ptr<std::vector<const Color32*>> masks;
    for (const Layer* folder : MaskingFolders(canvas, layer)) {
        // A camada não sabe que a máscara em volta mudou: a assinatura dela leva a da pasta.
        out.layer_revision = out.layer_revision * kRevisionMixPrime ^ folder->Revision();
        if (const Tile* mask = folder->MaskGrid().GetTile(tx, ty)) {
            out.tile_revision = out.tile_revision * kRevisionMixPrime ^ mask->Revision();
            if (!masks) {
                masks = std::make_shared<std::vector<const Color32*>>();
            }
            masks->push_back(mask->Data());
        }
    }
    out.folder_masks = std::move(masks);
}

void HideByOwnMask(const Layer& folder, int32_t tx, int32_t ty, Color32* pixels) {
    const Tile* mask = folder.MaskHides() ? folder.MaskGrid().GetTile(tx, ty) : nullptr;
    if (!mask) {
        return;
    }
    std::array<Color32, Tile::SIZE> line;
    TileRef ref{};
    ref.pixels = pixels;
    ref.mask_pixels = mask->Data();
    for (size_t row = 0; row < Tile::SIZE; ++row) {
        PrepareLayerRow(ref, row * Tile::SIZE, Tile::SIZE, line.data());
        std::copy(line.begin(), line.end(), pixels + row * Tile::SIZE);
    }
}

void CollectScopeRefs(const Canvas& canvas, int32_t tx, int32_t ty, const Layer* scope,
                      const LayerFilter* accept, std::vector<TileRef>& out_refs, const Layer* only_inside) {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (!layer || !layer->IsVisible() || NearestComposedFolder(canvas, *layer) != scope) {
            continue;   // o que está dentro de outra pasta composta à parte entra na referência dela
        }
        if (only_inside && !IsInsideFolder(canvas, *layer, only_inside->Id())) {
            continue;
        }
        if (layer->Type() == LayerType::Folder) {
            if (layer->HasBorder()) {
                Renderer::AddOutlinedRef(canvas, tx, ty, *layer, accept, out_refs);
            } else if (layer->IsolatesContent()) {
                AddIsolatedRef(canvas, tx, ty, *layer, accept, out_refs);
            }
            continue;
        }
        if (accept && !(*accept)(*layer)) {
            continue;
        }
        if (layer->HasBorder()) {
            Renderer::AddOutlinedRef(canvas, tx, ty, *layer, accept, out_refs);
            continue;
        }
        const Layer* base = ClipGroupBase(canvas, i);
        if (base && ClipGroupAccepted(canvas, *base, accept)) {
            if (TileRef member{}; MakeClipGroupMemberRef(canvas, tx, ty, i, member)) {
                AddToClipGroup(canvas, *base, member, out_refs);
            }
            continue;
        }
        if (TileRef ref{}; MakeLeafLayerRef(canvas, tx, ty, i, *layer, accept, ref)) {
            out_refs.push_back(ref);
        }
    }
}

bool ClipToFolder(const Canvas& canvas, int32_t tx, int32_t ty, const Layer& folder, TileRef& out) {
    auto content = std::make_shared<std::vector<TileRef>>();
    if (!folder.IsVisible()) {
        return false;
    }
    if (folder.HasBorder()) {
        Renderer::AddOutlinedRef(canvas, tx, ty, folder, nullptr, *content);
    } else if (folder.IsolatesContent()) {
        AddIsolatedRef(canvas, tx, ty, folder, nullptr, *content);
    } else {
        CollectScopeRefs(canvas, tx, ty, NearestComposedFolder(canvas, folder), nullptr, *content, &folder);
    }
    if (content->empty()) {
        return false;
    }
    for (const TileRef& inner : *content) {
        out.tile_revision = MixContentRevision(out.tile_revision, inner);
    }
    out.clip_content = std::move(content);
    return true;
}

void AddIsolatedRef(const Canvas& canvas, int32_t tx, int32_t ty, const Layer& folder,
                    const LayerFilter* accept, std::vector<TileRef>& out_refs) {
    const EffectiveLayerState state = ResolveCompositeLayerState(canvas, folder);
    if (!state.visible || state.opacity <= 0.0f) {
        return;
    }
    auto content = std::make_shared<std::vector<TileRef>>();
    CollectScopeRefs(canvas, tx, ty, &folder, accept, *content);
    if (content->empty()) {
        return;
    }
    uint32_t revision = folder.Revision();
    for (const TileRef& inner : *content) {
        revision = MixContentRevision(revision, inner);
    }
    TileRef ref{};
    ref.content = std::move(content);
    ref.opacity = state.opacity;
    ref.mode = folder.Mode();
    ref.layer_id = folder.Id();
    ref.canvas_layer_idx = static_cast<size_t>(canvas.FindLayerIndexById(folder.Id()));
    ref.layer_revision = revision;
    if (const Tile* mask = folder.MaskHides() ? folder.MaskGrid().GetTile(tx, ty) : nullptr) {
        ref.mask_pixels = mask->Data();
        ref.tile_revision = mask->Revision();
    }
    AddFolderMasks(canvas, tx, ty, folder, ref);
    out_refs.push_back(std::move(ref));
}

} // namespace RendererDetail

void Renderer::ResolveTileLayers(const Canvas& canvas, int32_t tx, int32_t ty, std::vector<TileRef>& out_refs,
                                 const LayerFilter* accept) {
    out_refs.clear();
    RendererDetail::CollectScopeRefs(canvas, tx, ty, nullptr, accept, out_refs);
}

} // namespace Draw
