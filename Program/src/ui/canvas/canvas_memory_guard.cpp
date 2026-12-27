#include "canvas_memory_guard.hpp"

#include "canvas_pointer_handler.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_widget.hpp"
#include "../../core/base/logger.hpp"
#include "../../core/base/memory_reserve.hpp"
#include "../../core/tiles/tile.hpp"

namespace Draw {

void CanvasMemoryGuard::AfterStrokeStep(CanvasWidget& w) {
    // Arm() que dá certo = a falta foi passageira (ou era um pedido absurdo): o traço segue.
    if (!MemoryReserve::IsSpent() || MemoryReserve::Arm()) {
        return;
    }
    if (!CanvasStrokeHandler::StrokeOpen(w)) {
        return;
    }
    LOG_WARN("Memória", "faltou memória no meio do traço: ele foi encerrado com o que já estava pintado");
    // Antes de encerrar: o fim do traço ainda pede memória (ladrilhos que voltam da placa).
    w.History().ReleaseMemory(w.History().CurrentMemoryBytes() / 2);
    Tile::ReleasePooledBuffers();
    CanvasPointerHandler::EndStrokeNow(w);
}

} // namespace Draw
