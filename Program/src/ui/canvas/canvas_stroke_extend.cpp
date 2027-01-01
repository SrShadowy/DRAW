#include "canvas_stroke_handler.hpp"
#include "canvas_auto_shape_handler.hpp"
#include "canvas_widget.hpp"

namespace Draw {

bool CanvasStrokeHandler::RecordsAutoShape(const CanvasWidget& w) {
    return !CanvasSymmetryHandler::StrokeHasCopies(w) && !w.guide_state_.snap.OnPath();
}

void CanvasStrokeHandler::ExtendStroke(CanvasWidget& w, const StrokePoint& pt) {
    if (!w.record_file_path_.empty() && !w.recorded_session_.strokes.empty()) {
        w.recorded_session_.strokes.back().points.push_back(pt);
    }
    w.brush_engine_.UpdateStroke(*w.canvas_, pt);
    CanvasSymmetryHandler::UpdateStroke(w, pt);
    if (RecordsAutoShape(w)) {
        CanvasAutoShapeHandler::RecordPoint(w, pt, false);
    }
    if (w.coop_stroke_layer_id_ >= 0 && w.coop_hooks_.stroke_point) {
        w.coop_last_raw_point_ = pt;
        w.coop_hooks_.stroke_point(pt);
    }
}

void CanvasStrokeHandler::ExtendAlongGuide(CanvasWidget& w, const StrokePoint& to) {
    CanvasGuideState& state = w.guide_state_;
    if (!state.snap.OnPath()) {
        return;
    }
    const std::vector<Vec2>& passed = state.snap.Passed();
    const StrokePoint from = state.path_last;
    state.path_last = to;
    if (passed.empty()) {
        return;
    }
    // Pressão, inclinação e tempo andam por igual entre os dois eventos.
    const double steps = static_cast<double>(passed.size() + 1);
    QRect dirty;
    for (size_t i = 0; i < passed.size(); ++i) {
        StrokePoint pt = StrokePoint::Lerp(from, to, static_cast<double>(i + 1) / steps);
        pt.pos = passed[i];
        ExtendStroke(w, pt);
        w.pending_dirty_tiles_.MarkRects(w.brush_engine_.LastDirtyTiles(), w.brush_engine_.LastDirtyTileRects());
        dirty = dirty.united(MapCanvasRectToScreen(w, w.brush_engine_.LastDirtyRect()));
    }
    w.update(dirty);
}

} // namespace Draw
