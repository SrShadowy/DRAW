#include "renderer_layer_ref.hpp"
#include "blend_row.hpp"
#include "group_outline.hpp"
#include "../core/layers/layer_tree.hpp"
#include <algorithm>
#include <memory>

// Contorno (F53) na pilha: a camada ou pasta contornada entra como UMA referência sintética com o
// conteúdo já composto numa região com margem e a borda aplicada (group_outline.cpp).

namespace Draw {

namespace {

// Mistura de revisões para a assinatura do conteúdo de uma pasta contornada (FNV + golden ratio).
constexpr uint32_t kRevisionMixPrime = 16777619u;
constexpr uint32_t kRevisionGolden = 2654435761u;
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

using RendererDetail::MakeLeafLayerRef;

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

    // Os filhos entram direto: o pulo de "camada dentro de pasta contornada" vale só para a pilha
    // de fora, não para a composição do próprio conteúdo da pasta.
    // Camada comum contornada: o "conteúdo" é ela mesma, sem o modo e a opacidade (que valem na
    // referência sintética, por cima da borda).
    const bool is_folder = outlined.Type() == LayerType::Folder;
    const LayerFilter inner = [&canvas, &outlined, is_folder, accept](const Layer& layer) {
        const bool inside = is_folder ? IsInsideFolder(canvas, layer, outlined.Id()) : (&layer == &outlined);
        return inside && (!accept || (*accept)(layer));
    };
    for (int32_t ty2 = ry0 / Tile::SIZE; ty2 <= (ry1 - 1) / Tile::SIZE; ++ty2) {
        for (int32_t tx2 = rx0 / Tile::SIZE; tx2 <= (rx1 - 1) / Tile::SIZE; ++tx2) {
            std::fill(tile_buf.begin(), tile_buf.end(), Color32::Transparent());
            std::vector<TileRef> content_refs;
            for (size_t i = 0; i < canvas.LayerCount(); ++i) {
                const Layer* child = canvas.GetLayer(i);
                if (!child || !inner(*child)) {
                    continue;
                }
                if (child->Type() == LayerType::Folder) {
                    if (child->HasBorder()) {
                        AddOutlinedRef(canvas, tx2, ty2, *child, &inner, content_refs);
                    }
                    continue;
                }
                if (child != &outlined && child->HasBorder()) {   // camada contornada dentro da pasta
                    AddOutlinedRef(canvas, tx2, ty2, *child, &inner, content_refs);
                    continue;
                }
                TileRef child_ref{};
                if (MakeLeafLayerRef(canvas, tx2, ty2, i, *child, &inner, child_ref)) {
                    if (!is_folder) {
                        child_ref.mode = BlendMode::Normal;
                        child_ref.opacity = kFullOpacity;
                    }
                    content_refs.push_back(child_ref);
                }
            }
            if (content_refs.empty()) {
                continue;
            }
            for (const TileRef& child_ref : content_refs) {
                // A revisão do efeito depende do conteúdo: pintar uma filha INVALIDA a projeção.
                content_revision = content_revision * kRevisionMixPrime ^ child_ref.layer_revision ^
                                   (child_ref.tile_revision * kRevisionGolden);
                for (int32_t row = 0; row < Tile::SIZE; ++row) {
                    BlendLayerRow(child_ref, tile_buf.data(), static_cast<size_t>(row) * Tile::SIZE);
                }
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
    // A opacidade e os modos dos filhos JÁ foram aplicados ao compor a pasta. A referência
    // sintética só cola o resultado (com a borda) na pilha: nada é aplicado duas vezes.
    ref.opacity = is_folder ? kFullOpacity : ResolveEffectiveLayerState(canvas, outlined).opacity;
    ref.mode = is_folder ? BlendMode::Normal : outlined.Mode();
    ref.layer_id = outlined.Id();
    ref.canvas_layer_idx = static_cast<size_t>(canvas.FindLayerIndexById(outlined.Id()));
    ref.layer_revision = content_revision;
    out_refs.push_back(std::move(ref));
}

} // namespace Draw
