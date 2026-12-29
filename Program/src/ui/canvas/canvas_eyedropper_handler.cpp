#include "canvas_eyedropper_handler.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_widget.hpp"
#include <cmath>

namespace Draw {

namespace {

Color32 ColorUnder(const Canvas& canvas, const QPointF& canvas_pos) {
    return canvas.SampleCompositedPixel(static_cast<int32_t>(std::floor(canvas_pos.x())),
                                        static_cast<int32_t>(std::floor(canvas_pos.y())));
}

bool OnSheet(const Canvas& canvas, const QPointF& canvas_pos) {
    return canvas_pos.x() >= 0 && canvas_pos.y() >= 0 && canvas_pos.x() < canvas.Width() &&
           canvas_pos.y() < canvas.Height();
}

} // namespace

void CanvasEyedropperHandler::Begin(CanvasWidget& w, Vec2 canvas_pos) {
    w.nav_.mode = CanvasNavigationState::Mode::Eyedropper;
    w.eyedropper_.before = w.brush_engine_.ActiveColor();
    w.setCursor(Qt::CrossCursor);
    Drag(w, canvas_pos);
}

void CanvasEyedropperHandler::Drag(CanvasWidget& w, Vec2 canvas_pos) {
    if (!w.canvas_) {
        return;
    }
    w.eyedropper_.picked = ColorUnder(*w.canvas_, QPointF(canvas_pos.x, canvas_pos.y));
    RefreshLoupe(w);
    emit w.colorPreviewed(w.eyedropper_.picked);
}

void CanvasEyedropperHandler::End(CanvasWidget& w) {
    if (w.canvas_) {
        emit w.colorPicked(w.eyedropper_.picked);   // só a cor final entra nas recentes
    }
}

void CanvasEyedropperHandler::PointerAt(CanvasWidget& w, const QPointF& screen_pos) noexcept {
    w.eyedropper_.at = screen_pos;
    w.eyedropper_.pointer_inside = true;
}

void CanvasEyedropperHandler::PointerLeft(CanvasWidget& w) {
    w.eyedropper_.pointer_inside = false;
    RefreshLoupe(w);
}

// Um clique aqui pegaria a cor? Mesma ordem do aperto (CanvasPointerHandler::ProcessPointerPress).
bool CanvasEyedropperHandler::WouldPick(const CanvasWidget& w) {
    if (!w.eyedropper_.pointer_inside || w.nav_.mode != CanvasNavigationState::Mode::None ||
        w.ModifierHeld(ModifierFunction::Pan) || w.is_mouse_drawing_ || CanvasStrokeHandler::StrokeOpen(w)) {
        return false;
    }
    if (w.active_tool_id_ == ToolId::Eyedropper) {
        return !w.transform_tool_.IsActive();
    }
    // Ctrl+Alt é o ajuste do pincel (F36c), não o conta-gotas.
    return w.TempEyedropperHeld(Qt::NoModifier) && !(w.held_keys_.ctrl && w.held_keys_.alt);
}

void CanvasEyedropperHandler::RefreshLoupe(CanvasWidget& w) {
    CanvasEyedropperState& state = w.eyedropper_;
    const bool dragging = w.nav_.mode == CanvasNavigationState::Mode::Eyedropper;
    const auto canvas_point = [&w](const QPointF& screen) {
        const Vec2 p = w.MapScreenToCanvas(screen);
        return QPointF(p.x, p.y);
    };
    const QPointF at = canvas_point(state.at);
    const bool wanted = w.canvas_ && state.loupe_enabled &&
                        (dragging || (WouldPick(w) && OnSheet(*w.canvas_, at)));
    if (!wanted) {
        if (state.loupe) {
            state.loupe->hide();
        }
        return;
    }
    if (!state.loupe) {
        state.loupe = new EyedropperLoupe();
    }
    const Canvas& canvas = *w.canvas_;
    EyedropperLoupe::Reading reading;
    reading.pixels = EyedropperLoupe::ReadGrid(
        at, canvas_point(state.at + QPointF(1, 0)), canvas_point(state.at + QPointF(0, 1)), 1,
        [&canvas](const QPointF& p) {
            if (!OnSheet(canvas, p)) {
                return QColor();
            }
            const Color32 color = ColorUnder(canvas, p);
            return QColor(color.r, color.g, color.b);
        });
    reading.current = dragging ? state.before : w.brush_engine_.ActiveColor();
    reading.now = dragging ? state.picked : ColorUnder(canvas, at);
    state.loupe->ShowFor(w, state.at, std::move(reading));
}

void CanvasEyedropperHandler::SetLoupeEnabled(CanvasWidget& w, bool enabled) {
    w.eyedropper_.loupe_enabled = enabled;
    RefreshLoupe(w);
}

} // namespace Draw
