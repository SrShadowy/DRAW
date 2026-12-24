#pragma once

#include "../core/tiles/sparse_grid.hpp"
#include "../core/base/types.hpp"
#include <cstdint>
#include <istream>
#include <limits>
#include <ostream>
#include <utility>
#include <vector>

namespace Draw {

// Quanto um documento ainda pode ocupar enquanto é lido. O arquivo comprime muito (centenas de bytes
// viram um ladrilho de 256 KB), então o que ele declara não serve de limite.
struct TileReadBudget {
    static constexpr uint64_t kUnlimited = std::numeric_limits<uint64_t>::max();

    int32_t cols = 0;   // folha, em ladrilhos
    int32_t rows = 0;
    // Tinta empurrada para fora da folha pelo Mover é guardada; acima disto, o excesso é descartado.
    uint64_t outside_left = 0;
    // Todos os ladrilhos do documento; acima disto, o arquivo é recusado.
    uint64_t tiles_left = kUnlimited;
    uint32_t dropped = 0;   // ladrilhos ilegíveis ou em excesso: em branco no documento
};

// Ladrilhos comprimidos (zlib) do .draw: um DrawTileHeader e o bloco comprimido por ladrilho.
// Usado pelos registros de camada (cor e máscara) e pelo apêndice de umidade (F21h).
void WriteCompressedTileGrid(std::ostream& file, const SparseGrid& grid,
                             const std::vector<std::pair<int32_t, int32_t>>& coords);
[[nodiscard]] Status ReadCompressedTileGrid(std::istream& file, SparseGrid& grid, uint32_t tile_count,
                                            TileReadBudget& budget);

} // namespace Draw
