#include "renderer.hpp"
#include "renderer_layer_ref.hpp"
#include <algorithm>

// F23c — composição parcial (só algumas camadas) para leitura pontual, fora do caminho da tela.

namespace Draw {

bool Renderer::ComposeTileStraight(const Canvas& canvas, int32_t tx, int32_t ty, const LayerFilter& accept,
                                   std::vector<TileRef>& scratch_refs, Color32* out) {
    ResolveTileLayers(canvas, tx, ty, scratch_refs, &accept);
    std::fill_n(out, Tile::PIXEL_COUNT, Color32::Transparent());
    if (scratch_refs.empty()) {
        return false;
    }
    for (const TileRef& ref : scratch_refs) {
        RendererDetail::BlendTileRef(ref, out);
    }
    return true;
}

} // namespace Draw
