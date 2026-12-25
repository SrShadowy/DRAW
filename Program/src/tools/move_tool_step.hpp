#pragma once

#include "move_tool.hpp"
#include <cstdint>
#include <unordered_set>

namespace Draw {

// O passo de histórico do Mover, por camada (a ferramenta está em move_tool.cpp).

void CollectTileKeys(const SparseGrid& grid, std::unordered_set<uint64_t>& keys);

// Depois de a camada andar (dx, dy): ladrilhos de antes e de depois, com os da máscara e da umidade;
// em Linework, os nós andam aqui e o passo guarda os traços. `paint_limits`: até onde pintá-los
// (LineworkPaintLimits). Soma os ladrilhos mudados em `dirty_keys`.
[[nodiscard]] HistoryItem BuildMoveStep(const MoveTool::MovedLayer& moved, Layer& layer, const RectI& paint_limits,
                                        int32_t dx, int32_t dy, std::unordered_set<uint64_t>& dirty_keys);

} // namespace Draw
