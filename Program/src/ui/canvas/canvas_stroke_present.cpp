#include "canvas_stroke_present.hpp"
#include "canvas_auto_shape_redraw.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_stroke_landing.hpp"
#include "canvas_widget.hpp"
#include "../common/window_system_flush.hpp"
#include <chrono>
#include <cmath>

namespace Draw {

namespace {

// O anel é calculado a partir do ponto de tela do evento; aqui o ponto volta do canvas para a
// tela, e o arredondamento da ida e volta pode cair um pixel ao lado.
constexpr int kRoundTripSlackPx = 1;

} // namespace

StrokePresentScope::StrokePresentScope(CanvasWidget& widget, BrushEngine& engine)
    : widget_(widget), engine_(engine) {
    CanvasPerfMonitor& perf = widget_.PerfMonitor();
    opened_wait_ = !perf.HasUnshownWork();
    perf.MarkUnshownWork();
    engine_.SetStampObserver([this]() {
        stamped_ = true;
        CanvasStrokeHandler::PresentStampedIfOverdue(widget_, engine_);
    });
}

StrokePresentScope::~StrokePresentScope() {
    engine_.SetStampObserver({});
    if (opened_wait_ && !stamped_) {
        widget_.PerfMonitor().ClearUnshownWork();   // o passo não pintou: não há o que esperar
    }
}

void CanvasStrokeHandler::EndEngineStroke(CanvasWidget& w) {
    const StrokePresentScope present(w, w.brush_engine_);
    w.brush_engine_.EndStroke(*w.canvas_);
}

void CanvasStrokeHandler::FinishEnginePath(CanvasWidget& w) {
    const StrokePresentScope present(w, w.brush_engine_);
    w.brush_engine_.FinishStrokePath(*w.canvas_);
    w.pending_dirty_tiles_.MarkRects(w.brush_engine_.LastDirtyTiles(), w.brush_engine_.LastDirtyTileRects());
    w.update(MapCanvasRectToScreen(w, w.brush_engine_.LastDirtyRect()));
}

bool CanvasStrokeHandler::PenInStroke(const CanvasWidget& w) {
    return w.brush_engine_.IsInStroke() && !CanvasStrokeLanding::Active(w) && !CanvasAutoShapeRedraw::Active(w);
}

QRect CanvasStrokeHandler::CursorRingScreenRectNow(const CanvasWidget& w) {
    const Vec2 at = w.CanvasToScreen(w.cursor_canvas_pos_, Vec2(w.width() * 0.5, w.height() * 0.5));
    const QPoint screen_pt(static_cast<int>(std::round(at.x)), static_cast<int>(std::round(at.y)));
    return CalculateCursorScreenRect(w, screen_pt)
        .adjusted(-kRoundTripSlackPx, -kRoundTripSlackPx, kRoundTripSlackPx, kRoundTripSlackPx);
}

void CanvasStrokeHandler::PresentStampedIfOverdue(CanvasWidget& w, const BrushEngine& engine) {
    CanvasPerfMonitor& perf = w.perf_monitor_;
    if (perf.UnshownWorkMs() < kStrokePresentIntervalMs) {
        return;
    }
    perf.ClearUnshownWork();
    const auto present_begin = std::chrono::steady_clock::now();
    if (w.isVisible()) {
        w.brush_engine_.EndAcceleratedStep();   // F64d: ladrilhos em dia, salvo com a camada na placa
        // O que o passo pintou até aqui. Ao fim do passo o canvas marca tudo de novo (o mesmo
        // conjunto ou maior), então nada fica sem recompor.
        w.pending_dirty_tiles_.MarkRects(engine.LastDirtyTiles(), engine.LastDirtyTileRects());
        // O anel do cursor já está na posição deste evento: vai junto, com o lugar antigo dele.
        QRegion region(MapCanvasRectToScreen(w, engine.LastDirtyRect()));
        region += w.last_cursor_screen_rect_;
        region += CursorRingScreenRectNow(w);
        w.repaint(region.intersected(w.rect()));
        FlushWindowSystem();
    }
    perf.AddStrokePresentMs(
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - present_begin).count());
    perf.MarkUnshownWork();   // o passo continua: a espera recomeça daqui
}

} // namespace Draw
