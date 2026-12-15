#pragma once

#include "../core/selection/selection.hpp"
#include "../core/tiles/sparse_grid.hpp"
#include "../core/base/types.hpp"
#include "bucket_fill_mask.hpp"
#include <cstdint>
#include <unordered_map>

namespace Draw {

// F23 — escrita do balde. Pinta a região na grade: cobertura cheia dentro dela e, com borda suave,
// parcial (vizinhos / 9) no anel de 1 px em volta. Com transparência bloqueada só a cor muda e pixel
// transparente não é tocado. `grew` = a região foi expandida (pode sair da seleção). Guarda cada tile
// original antes da primeira escrita nele (desfazer). Devolve a caixa dos pixels escritos.
[[nodiscard]] RectI WriteBucketRegion(SparseGrid& grid, const Selection& sel, const FillMask& region,
                                      Color32 fill, bool antialias, bool lock_alpha, bool grew,
                                      std::unordered_map<uint64_t, TilePtr>* out_old_tiles);

} // namespace Draw
