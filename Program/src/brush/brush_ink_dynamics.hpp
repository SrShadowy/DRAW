#pragma once

#include "brush_tile_stamper.hpp"
#include "../core/canvas.hpp"
#include <unordered_map>
#include <vector>

namespace Draw {

// Estado contínuo de carregamento e mistura da tinta na ponta durante um traço.
struct InkState {
    Color32 active_color;
    Color32 picked_ink_color;
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
};

// Amostra a cor subjacente no início do traço para Smudge, Brush e WaterColor.
void InitializeStrokeInk(const Canvas& canvas,
                         const Layer* layer,
                         const BrushParams& params,
                         Vec2 start_pos,
                         InkState& ink);

// Atualiza o carregamento contínuo da ponta durante um dab de Brush ou WaterColor.
void UpdateDabInkDynamics(const Canvas& canvas,
                          const SparseGrid& grid,
                          const BrushParams& params,
                          Vec2 dab_pos,
                          InkState& ink,
                          double& in_out_dab_alpha);

// Prepara a lista de TileWorkItem dentro da área delimitada pelo dab e captura snapshots de undo.
void CollectDabTileWorkItems(const BrushParams& params,
                             SparseGrid& grid,
                             Vec2 dab_pos,
                             double r_outer2,
                             double r_inner2,
                             const RectI& pixel_bounds,
                             std::unordered_map<uint64_t, TilePtr>& stroke_old_tiles,
                             std::vector<TileWorkItem>& out_work_list);

} // namespace Draw
