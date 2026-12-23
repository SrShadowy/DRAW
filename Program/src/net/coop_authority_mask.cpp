// CoopAuthority: a máscara da camada na sala (F25). Separado de coop_authority_c4.cpp (teto G5).

#include "coop_authority.hpp"

#include "../core/tiles/sparse_grid.hpp"

#include <algorithm>

namespace Draw::Coop {

bool CoopAuthority::LayerEditable(int32_t plane, bool changes_mask) const {
    const Layer* layer = FindPlaneLayer(canvas_, plane);
    const bool raster = layer && layer->Type() == LayerType::Raster && !layer->IsLinework();
    return raster && (!IsMaskPlane(plane) || layer->HasMask() || changes_mask);
}

// A camada está como quem pediu a viu? Tirar a máscara exige ainda que o pedido cubra tudo o que ela
// tem agora: senão apagaria sem aviso o que outro participante acabou de pintar nela.
bool CoopAuthority::MaskChangeFits(int32_t plane, const MaskChange& change,
                                   const std::vector<std::pair<int32_t, int32_t>>& tiles) const {
    if (!change.Any()) {
        return true;
    }
    const Layer* layer = FindPlaneLayer(canvas_, plane);
    if (!layer || MaskStateOf(*layer) != change.before) {
        return false;
    }
    if (change.after != MaskState::None) {
        return true;
    }
    if (HasOpenStroke(plane)) {
        return false;
    }
    // Fora da folha (sobra de um mover) não conta: ninguém vê nem consegue endereçar num pedido.
    const int32_t cols = (canvas_.Width() + Tile::SIZE - 1) / Tile::SIZE;
    const int32_t rows = (canvas_.Height() + Tile::SIZE - 1) / Tile::SIZE;
    const auto& grid = layer->MaskGrid().Tiles();
    return std::all_of(grid.begin(), grid.end(), [&](const auto& entry) {
        const std::pair<int32_t, int32_t> at{SparseGrid::KeyToTileX(entry.first),
                                             SparseGrid::KeyToTileY(entry.first)};
        const bool outside = at.first < 0 || at.second < 0 || at.first >= cols || at.second >= rows;
        return outside || !entry.second || entry.second->IsCompletelyTransparent() ||
               std::find(tiles.begin(), tiles.end(), at) != tiles.end();
    });
}

// O anfitrião tirou a máscara com este traço aberto nela: o que ele pintou depois sai de todos.
CommitResult CoopAuthority::DiscardMaskStroke(uint16_t peer, uint32_t client_ref, int32_t plane, Layer& layer,
                                              const std::vector<std::pair<int32_t, int32_t>>& tiles) {
    for (const auto& [tx, ty] : tiles) {
        layer.MaskGrid().RemoveTile(tx, ty);
    }
    CommitResult result = MakeCommit(peer, client_ref, CommitKind::Stroke, plane, tiles);
    result.header.mask_state = MaskState::None;
    return result;
}

} // namespace Draw::Coop
