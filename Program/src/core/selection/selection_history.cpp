// Snapshot de seleção para o histórico. Fica separado de selection.cpp para os dois arquivos
// continuarem abaixo do teto de linhas (G5).

#include "selection.hpp"
#include <cstring>

namespace Draw {

Selection Selection::SharedSnapshot() const {
    Selection snapshot;
    snapshot.revision_ = revision_;
    snapshot.kind_ = kind_;
    snapshot.bounds_ = bounds_;
    // Retângulo não usa máscara; None também não. Só a máscara vale um compartilhamento.
    if (kind_ == SelectionKind::Mask) {
        snapshot.mask_grid_ = mask_grid_.ShareTiles();
    }
    return snapshot;
}

void Selection::AssignShared(const Selection& other) {
    if (this == &other) {
        return;
    }
    kind_ = other.kind_;
    bounds_ = other.bounds_;
    mask_grid_ = (other.kind_ == SelectionKind::Mask)
        ? other.mask_grid_.ShareTiles()
        : SparseGrid();
    Touch();
}

bool Selection::SameState(const Selection& other) const {
    // Revisão é única por mutação: revisões iguais (não nulas) = mesmo estado, sem varrer máscara.
    if (revision_ != 0 && revision_ == other.revision_) {
        return true;
    }
    if (kind_ != other.kind_) {
        return false;
    }
    if (kind_ == SelectionKind::None) {
        return true;
    }
    if (bounds_.x0 != other.bounds_.x0 || bounds_.y0 != other.bounds_.y0 ||
        bounds_.x1 != other.bounds_.x1 || bounds_.y1 != other.bounds_.y1) {
        return false;
    }
    if (kind_ == SelectionKind::Rect) {
        return true;
    }

    const auto& tiles = mask_grid_.Tiles();
    const auto& other_tiles = other.mask_grid_.Tiles();
    if (tiles.size() != other_tiles.size()) {
        return false;
    }
    for (const auto& [key, tile] : tiles) {
        const auto it = other_tiles.find(key);
        if (it == other_tiles.end() || !tile || !it->second) {
            return false;
        }
        if (tile == it->second) {
            continue;   // mesma máscara compartilhada
        }
        if (std::memcmp(tile->Data(), it->second->Data(), Tile::BYTE_SIZE) != 0) {
            return false;
        }
    }
    return true;
}

} // namespace Draw
