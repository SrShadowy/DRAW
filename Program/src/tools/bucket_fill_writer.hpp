#pragma once

#include "../core/selection/selection.hpp"
#include "../core/tiles/sparse_grid.hpp"
#include "../core/base/types.hpp"
#include "bucket_fill_mask.hpp"
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace Draw {

// O que a escrita faz com o pixel que já está lá.
enum class FillRule : uint8_t {
    Paint,       // a cor entra por cima
    KeepAlpha,   // transparência bloqueada: só a cor muda
    MaskValue    // F25: o alfa é quanto a máscara esconde, e anda até o da tinta
};

// F23 — escrita do balde. Pinta a região na grade: cobertura cheia dentro dela e, com borda suave,
// parcial (vizinhos / 9) no anel de 1 px em volta. Com transparência bloqueada pixel
// transparente não é tocado. `grew` = a região foi expandida (pode sair da seleção). Guarda cada tile
// original antes da primeira escrita nele (desfazer). Devolve a caixa dos pixels escritos.
[[nodiscard]] RectI WriteBucketRegion(SparseGrid& grid, const Selection& sel, const FillMask& region,
                                      Color32 fill, bool antialias, FillRule rule, bool grew,
                                      std::unordered_map<uint64_t, TilePtr>* out_old_tiles);

// F63 — escrita por cobertura (0–255) em cada pixel de `area`: `coverage_row(y, row)` preenche a linha y
// (row[i] = pixel area.x0 + i). Cobertura cheia = a mesma escrita do balde; parcial mistura a cor por
// cima e, com a cor transparente, apaga na mesma proporção. Seleção e transparência bloqueada valem.
using CoverageRowFn = std::function<void(int32_t y, std::vector<uint8_t>& row)>;
[[nodiscard]] RectI WriteBucketCoverage(SparseGrid& grid, const Selection& sel, const RectI& area,
                                        const CoverageRowFn& coverage_row, Color32 fill, FillRule rule,
                                        std::unordered_map<uint64_t, TilePtr>* out_old_tiles);

} // namespace Draw
