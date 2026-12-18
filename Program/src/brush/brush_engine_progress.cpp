#include "brush_engine.hpp"
#include "brush_ink_dynamics.hpp"

// BrushEngine: o que cada carimbo deixa para quem acompanha o passo do traço. Separado de
// brush_engine.cpp (teto G5).

namespace Draw {

// Todo carimbo (comum, cerdas, fita) passa por aqui: os ladrilhos dele entram no que o passo sujou
// e, só depois, quem observa é avisado.
void BrushEngine::NoteDirty(const std::vector<std::pair<int32_t, int32_t>>& tiles, const RectI& bounds) {
    AccumulateDirtyTiles(tiles, bounds, last_dirty_tiles_, last_dirty_tile_rects_, last_dirty_rect_);
    if (stamp_observer_) {
        stamp_observer_();
    }
}

} // namespace Draw
