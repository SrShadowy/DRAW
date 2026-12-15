#pragma once

#include "../core/tiles/sparse_grid.hpp"
#include "../core/base/types.hpp"
#include <cstdint>
#include <istream>
#include <ostream>
#include <utility>
#include <vector>

namespace Draw {

// Ladrilhos comprimidos (zlib) do .draw: um DrawTileHeader e o bloco comprimido por ladrilho.
// Usado pelos registros de camada (cor e máscara) e pelo apêndice de umidade (F21h).
void WriteCompressedTileGrid(std::ostream& file, const SparseGrid& grid,
                             const std::vector<std::pair<int32_t, int32_t>>& coords);
[[nodiscard]] Status ReadCompressedTileGrid(std::istream& file, SparseGrid& grid, uint32_t tile_count,
                                            uint32_t& dropped);

} // namespace Draw
