#pragma once

#include "history_manager.hpp"

namespace Draw {

// Aplica ou reverte uma mutação de propriedade de camada durante Undo/Redo.
void ApplyLayerPropertyTransition(Layer& layer,
                                  const LayerPropertyChangeData& change,
                                  bool revert);

// Restaura um conjunto de ladrilhos capturados para a camada identificada (cor e, F21h, umidade).
void ApplyTileSnapshotSet(Canvas& canvas,
                          int layer_id,
                          const std::vector<std::pair<uint64_t, TilePtr>>& tiles,
                          const std::vector<std::pair<uint64_t, TilePtr>>& wet_tiles = {});

// Aplica o conjunto completo de redimensionamento e grades resultante de um recorte.
void ApplyCropSnapshot(Canvas& canvas,
                       int32_t width,
                       int32_t height,
                       const std::vector<std::pair<int, SparseGrid>>& grids);

// Executa um item de histórico na direção solicitada (is_undo=true para desfazer).
void ExecuteHistoryTransition(Canvas& canvas, const HistoryItem& item, bool is_undo);

} // namespace Draw
