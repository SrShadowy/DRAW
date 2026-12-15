#pragma once

#include "brush_tile_stamper.hpp"
#include "../core/effects/wet_paint.hpp"
#include <unordered_map>
#include <vector>

namespace Draw {

// F21h (ADR 002) — grava a umidade do carimbo no plano da camada: em cada pixel coberto, a
// quantidade fica no máximo entre a que estava molhada e a cobertura do carimbo, e a célula seca
// em `dry_at` (o maior entre o dela, se ainda molhada, e o novo). O primeiro toque de cada ladrilho
// guarda uma cópia em `old_wet_tiles` (desfazer, como stroke_old_tiles_).
void DepositWetDab(const DabContext& ctx,
                   const std::vector<TileWorkItem>& work_list,
                   SparseGrid& wet_grid,
                   uint32_t now,
                   uint32_t dry_at,
                   std::unordered_map<uint64_t, TilePtr>& old_wet_tiles);

} // namespace Draw
