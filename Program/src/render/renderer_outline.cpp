#include "renderer_layer_ref.hpp"
#include "group_outline.hpp"
#include "../core/layers/layer_tree.hpp"
#include <algorithm>
#include <memory>

// Contorno (F53) na pilha: a camada ou pasta contornada entra como UMA referência sintética com o
// conteúdo já composto numa região com margem e a borda aplicada (group_outline.cpp).

namespace Draw {

namespace {

constexpr float kFullOpacity = 1;   // conteúdo já com opacidade aplicada: colar sem mudar

[[nodiscard]] bool FolderHasAcceptedContent(const Canvas& canvas, const Layer& folder,
                                            const LayerFilter* accept) noexcept {
    if (!accept || folder.Type() != LayerType::Folder) {
        return !accept || (*accept)(folder);
    }
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->Type() != LayerType::Folder &&
            IsInsideFolder(canvas, *layer, folder.Id()) && (*accept)(*layer)) {
            return true;
        }
    }
    return false;
}

} // namespace

using RendererDetail::BlendTileRef;
using RendererDetail::CollectScopeRefs;
using RendererDetail::MakeLeafLayerRef;
using RendererDetail::MixContentRevision;

void Renderer::AddOutlinedRef(const Canvas& canvas, int32_t tx, int32_t ty,
                              const Layer& outlined, const LayerFilter* accept,
                              std::vector<TileRef>& out_refs) {
    if (!ResolveEffectiveLayerState(canvas, outlined).visible ||
        !FolderHasAcceptedContent(canvas, outlined, accept)) {
        return;
    }
    const int32_t tile_left = tx * Tile::SIZE;
    const int32_t tile_top = ty * Tile::SIZE;
    // A margem cobre a largura da borda: a transformada de distância precisa ver a silhueta de
    // fora do ladrilho para a borda não parar na fronteira dele.
    const int32_t margin = GroupOutlineReachPx(outlined.Border());
    const int32_t rx0 = std::max<int32_t>(0, tile_left - margin);
    const int32_t ry0 = std::max<int32_t>(0, tile_top - margin);
    const int32_t rx1 = std::min<int32_t>(canvas.Width(), tile_left + Tile::SIZE + margin);
    const int32_t ry1 = std::min<int32_t>(canvas.Height(), tile_top + Tile::SIZE + margin);
    if (rx0 >= rx1 || ry0 >= ry1) {
        return;
    }
    const int32_t region_w = rx1 - rx0;
    const int32_t region_h = ry1 - ry0;
    std::vector<Color32> region(static_cast<size_t>(region_w) * static_cast<size_t>(region_h),
                                Color32::Transparent());
    std::vector<Color32> tile_buf(Tile::PIXEL_COUNT, Color32::Transparent());
    uint32_t content_revision = outlined.Revision();

    // Camada comum contornada: o "conteúdo" é ela mesma, sem o modo e a opacidade (que valem na
    // referência sintética, por cima da borda).
    const bool is_folder = outlined.Type() == LayerType::Folder;
    const size_t outlined_index = static_cast<size_t>(canvas.FindLayerIndexById(outlined.Id()));
    for (int32_t ty2 = ry0 / Tile::SIZE; ty2 <= (ry1 - 1) / Tile::SIZE; ++ty2) {
        for (int32_t tx2 = rx0 / Tile::SIZE; tx2 <= (rx1 - 1) / Tile::SIZE; ++tx2) {
            std::fill(tile_buf.begin(), tile_buf.end(), Color32::Transparent());
            std::vector<TileRef> content_refs;
            if (is_folder) {
                CollectScopeRefs(canvas, tx2, ty2, &outlined, accept, content_refs);
            } else if (TileRef own{}; MakeLeafLayerRef(canvas, tx2, ty2, outlined_index, outlined, accept, own)) {
                own.mode = BlendMode::Normal;
                own.opacity = kFullOpacity;
                own.folder_masks = nullptr;   // vale por cima da borda, na referência sintética
                content_refs.push_back(own);
            }
            if (content_refs.empty()) {
                continue;
            }
            for (const TileRef& child_ref : content_refs) {
                content_revision = MixContentRevision(content_revision, child_ref);
                BlendTileRef(child_ref, tile_buf.data());
            }
            if (is_folder) {   // como na camada comum: a borda segue o que a máscara deixa à mostra
                RendererDetail::HideByOwnMask(outlined, tx2, ty2, tile_buf.data());
            }
            const int32_t cx0 = std::max(rx0, tx2 * Tile::SIZE);
            const int32_t cy0 = std::max(ry0, ty2 * Tile::SIZE);
            const int32_t cx1 = std::min(rx1, tx2 * Tile::SIZE + Tile::SIZE);
            const int32_t cy1 = std::min(ry1, ty2 * Tile::SIZE + Tile::SIZE);
            for (int32_t y = cy0; y < cy1; ++y) {
                std::copy_n(tile_buf.data() + static_cast<size_t>(y - ty2 * Tile::SIZE) * Tile::SIZE +
                                static_cast<size_t>(cx0 - tx2 * Tile::SIZE),
                            static_cast<size_t>(cx1 - cx0),
                            region.data() + static_cast<size_t>(y - ry0) * static_cast<size_t>(region_w) +
                                static_cast<size_t>(cx0 - rx0));
            }
        }
    }

    auto owned = std::make_shared<std::vector<Color32>>(Tile::PIXEL_COUNT);
    ApplyGroupOutline(region.data(), region_w, region_h, tile_left - rx0, tile_top - ry0,
                      outlined.Border(), owned->data());

    TileRef ref;
    ref.pixels = owned->data();
    ref.owned_pixels = std::move(owned);
    // Pasta só com contorno: a opacidade dela JÁ foi aplicada às camadas de dentro, a referência só
    // cola o resultado. Pasta isolada e camada comum: o modo e a opacidade entram aqui, uma vez.
    const bool applies_own_look = !is_folder || outlined.IsolatesContent();
    ref.opacity = applies_own_look ? ResolveCompositeLayerState(canvas, outlined).opacity : kFullOpacity;
    ref.mode = applies_own_look ? outlined.Mode() : BlendMode::Normal;
    ref.layer_id = outlined.Id();
    ref.canvas_layer_idx = outlined_index;
    ref.layer_revision = content_revision;
    RendererDetail::AddFolderMasks(canvas, tx, ty, outlined, ref);
    out_refs.push_back(std::move(ref));
}

} // namespace Draw
