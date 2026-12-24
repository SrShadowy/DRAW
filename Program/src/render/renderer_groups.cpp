#include "renderer_layer_ref.hpp"
#include "blend_row.hpp"
#include "../core/layers/layer_tree.hpp"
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

void BlendTileRef(const TileRef& ref, Color32* accum, const TileSpan& span) {
    if (ref.content) {
        std::vector<Color32> composed(Tile::PIXEL_COUNT, Color32::Transparent());
        for (const TileRef& inner : *ref.content) {
            BlendTileRef(inner, composed.data(), span);
        }
        TileRef flat = ref;
        flat.content = nullptr;
        flat.pixels = composed.data();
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

void CollectScopeRefs(const Canvas& canvas, int32_t tx, int32_t ty, const Layer* scope,
                      const LayerFilter* accept, std::vector<TileRef>& out_refs) {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (!layer || !layer->IsVisible() || NearestComposedFolder(canvas, *layer) != scope) {
            continue;   // o que está dentro de outra pasta composta à parte entra na referência dela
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
        if (TileRef ref{}; MakeLeafLayerRef(canvas, tx, ty, i, *layer, accept, ref)) {
            out_refs.push_back(ref);
        }
    }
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
    out_refs.push_back(std::move(ref));
}

} // namespace RendererDetail

void Renderer::ResolveTileLayers(const Canvas& canvas, int32_t tx, int32_t ty, std::vector<TileRef>& out_refs,
                                 const LayerFilter* accept) {
    out_refs.clear();
    RendererDetail::CollectScopeRefs(canvas, tx, ty, nullptr, accept, out_refs);
}

} // namespace Draw
