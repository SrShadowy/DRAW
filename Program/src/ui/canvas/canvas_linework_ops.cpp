#include "canvas_linework_ops.hpp"
#include "canvas_render_handler.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

namespace Draw {

namespace {

// Tolerâncias em pixels de TELA (convertidas para canvas pelo zoom atual).
constexpr double kHitTolerancePx = 6;
constexpr double kFreehandSimplifyPx = 1.5;
constexpr double kDuplicateNodePx = 2;
// Ferramenta Pressure: arrastar 100 px de tela para a direita soma uma unidade de pressão.
constexpr double kPressurePerScreenPx = 0.01;
constexpr size_t kMinNodesForStroke = 2;

double ScreenToCanvasDistance(const CanvasWidget& w, double screen_px) {
    return screen_px / std::max(w.ViewportZoom(), ViewState::kMinZoom);
}

}  // namespace

Layer* LineworkOps::EditableLayer(CanvasWidget& w) {
    if (!w.canvas_) {
        return nullptr;
    }
    Layer* layer = w.canvas_->ActiveLayer();
    const bool editable = layer && layer->IsLinework() && layer->IsVisible() && !layer->IsLocked();
    return editable ? layer : nullptr;
}

void LineworkOps::Finish(CanvasWidget& w, DocumentTransaction& tx) {
    if (w.coop_hooks_.linework_changed) {
        for (const auto& [layer_id, log] : tx.LineworkLogs()) {
            if (!log.Empty()) {
                w.coop_hooks_.linework_changed(layer_id, log);
            }
        }
    }
    tx.Commit();
    emit w.historyChanged();
    emit w.strokeUpdated();
    emit w.strokeFinished();
    w.update();
}

void LineworkOps::CommitNewStroke(CanvasWidget& w, std::vector<ControlNode> nodes,
                            LineworkInterpolation interpolation, const char* description) {
    Layer* layer = EditableLayer(w);
    if (!layer || nodes.empty()) {
        return;
    }
    LineworkStroke stroke;
    stroke.nodes = std::move(nodes);
    stroke.interpolation = interpolation;
    auto tx = w.BeginTransaction(description);
    RectI dirty;
    if (tx.AddLineworkStroke(layer->Id(), std::move(stroke), &dirty) == kInvalidStrokeId) {
        return;
    }
    CanvasRenderHandler::MarkRectDirty(w, dirty);
    Finish(w, tx);
}

ControlNode LineworkOps::NewNode(CanvasWidget& w, Vec2 pos, float pressure) {
    ControlNode n;
    n.position = pos;
    n.pressure = pressure;
    n.weight = w.linework_state_.weight_px;
    n.color = w.brush_engine_.ActiveColor();
    return n;
}

void LineworkOps::FinishPen(CanvasWidget& w) {
    auto& st = w.linework_state_;
    if (st.freehand.empty()) {
        return;
    }
    auto nodes = BuildNodesFromFreehand(st.freehand, st.weight_px, w.brush_engine_.ActiveColor(),
                                        ScreenToCanvasDistance(w, kFreehandSimplifyPx));
    st.freehand.clear();
    CommitNewStroke(w, std::move(nodes), LineworkInterpolation::Smooth, DRAW_UI_TEXT("Draw::UiText", "Linework: Pen"));
}

void LineworkOps::AddPendingNode(CanvasWidget& w, Vec2 pos) {
    auto& nodes = w.linework_state_.pending_nodes;
    const double min_gap = ScreenToCanvasDistance(w, kDuplicateNodePx);
    if (!nodes.empty() && (nodes.back().position - pos).Length() < min_gap) {
        return;
    }
    nodes.push_back(NewNode(w, pos, kLineworkDefaultPressure));
    w.update();
}

bool LineworkOps::FinishPending(CanvasWidget& w) {
    auto& st = w.linework_state_;
    if (st.pending_nodes.empty()) {
        return false;
    }
    std::vector<ControlNode> nodes = std::move(st.pending_nodes);
    st.pending_nodes.clear();
    if (nodes.size() >= kMinNodesForStroke) {
        const bool line = (w.active_tool_id_ == ToolId::LineworkLine);
        CommitNewStroke(w, std::move(nodes),
                        line ? LineworkInterpolation::Linear : LineworkInterpolation::Smooth,
                        line ? DRAW_UI_TEXT("Draw::UiText", "Linework: Line") : DRAW_UI_TEXT("Draw::UiText", "Linework: Curve"));
    }
    w.update();
    return true;
}

void LineworkOps::BeginNodeDrag(CanvasWidget& w, Layer& layer, const CanvasPointerEvent& ev) {
    const LineworkModel& model = *layer.Linework();
    const double tolerance = ScreenToCanvasDistance(w, kHitTolerancePx);
    const bool editing = w.active_tool_id_ == ToolId::LineworkEdit;
    const auto node = FindNearestNode(model, ev.canvas_pos, tolerance);
    const auto point = editing ? FindCurvePoint(model, ev.canvas_pos, tolerance) : std::nullopt;
    if (editing && (ev.modifiers & Qt::ShiftModifier) && (node || point)) {
        BeginStrokeMove(w, *model.FindStroke(node ? node->stroke : point->stroke), ev.canvas_pos);
        return;
    }
    const bool cutting = editing && (ev.modifiers & Qt::ControlModifier);
    if (node && cutting) {
        DeleteNode(w, layer, *node);
    } else if (node) {
        StartNodeDrag(w, layer, *node, ev);
    } else if (point && cutting) {
        CutStroke(w, layer, *point);
    } else if (point) {
        NodeInsertion inserted = InsertNodeAt(*model.FindStroke(point->stroke), point->param);
        OpenDrag(w);
        CanvasRenderHandler::MarkRectDirty(w, w.linework_state_.drag_tx->ReplaceLineworkStroke(
            layer.Id(), point->stroke, std::move(inserted.stroke)));
        StartNodeDrag(w, layer, NodeHit{point->stroke, inserted.node}, ev);
    }
}

void LineworkOps::OpenDrag(CanvasWidget& w) {
    w.linework_state_.drag_tx = std::make_unique<DocumentTransaction>(
        w.BeginTransaction(w.active_tool_id_ == ToolId::LineworkEdit ? DRAW_UI_TEXT("Draw::UiText", "Linework: Edit") : DRAW_UI_TEXT("Draw::UiText", "Linework: Pressure")));
}

void LineworkOps::StartNodeDrag(CanvasWidget& w, Layer& layer, const NodeHit& hit, const CanvasPointerEvent& ev) {
    auto& st = w.linework_state_;
    if (!st.drag_tx) {
        OpenDrag(w);
    }
    const ControlNode& node = layer.Linework()->FindStroke(hit.stroke)->nodes[hit.node];
    st.drag_stroke = hit.stroke;
    st.drag_node = hit.node;
    st.drag_grab = node.position - ev.canvas_pos;
    st.drag_start_screen_x = ev.screen_pos.x;
    st.drag_start_pressure = node.pressure;
}

void LineworkOps::BeginStrokeMove(CanvasWidget& w, const LineworkStroke& stroke, Vec2 from) {
    auto& st = w.linework_state_;
    OpenDrag(w);
    st.drag_stroke = stroke.id;
    st.moving = stroke;
    st.moving_from = from;
}

void LineworkOps::CutStroke(CanvasWidget& w, Layer& layer, const CurveHit& point) {
    const LineworkStroke& stroke = *layer.Linework()->FindStroke(point.stroke);
    std::vector<LineworkStroke> pieces = RemainingPieces(stroke, {{point.param, point.param}});
    if (pieces.size() < 2 && !stroke.is_closed) {
        return;   // na pontinha: não há o que separar
    }
    auto tx = w.BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Linework: cortar traço"));
    CanvasRenderHandler::MarkRectDirty(w, ReplaceWithPieces(tx, layer, point.stroke, std::move(pieces)));
    Finish(w, tx);
}

void LineworkOps::DeleteNode(CanvasWidget& w, Layer& layer, const NodeHit& hit) {
    LineworkStroke stroke = WithoutNode(*layer.Linework()->FindStroke(hit.stroke), hit.node);
    auto tx = w.BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Linework: apagar nó"));
    const RectI dirty = (stroke.nodes.size() < kMinNodesForStroke)
        ? tx.RemoveLineworkStroke(layer.Id(), hit.stroke)
        : tx.ReplaceLineworkStroke(layer.Id(), hit.stroke, std::move(stroke));
    CanvasRenderHandler::MarkRectDirty(w, dirty);
    Finish(w, tx);
}

void LineworkOps::UpdateNodeDrag(CanvasWidget& w, Layer& layer, Vec2 canvas_pos, double screen_x) {
    auto& st = w.linework_state_;
    const LineworkStroke* current = layer.Linework()->FindStroke(st.drag_stroke);
    if (st.drag_tx && current && st.moving) {
        LineworkStroke moved = *st.moving;
        for (ControlNode& node : moved.nodes) {
            node.position = node.position + (canvas_pos - st.moving_from);
        }
        CanvasRenderHandler::MarkRectDirty(w, st.drag_tx->ReplaceLineworkStroke(layer.Id(), st.drag_stroke, std::move(moved)));
        return;
    }
    if (!st.drag_tx || !current || st.drag_node >= current->nodes.size()) {
        return;
    }
    LineworkStroke updated = *current;
    ControlNode& node = updated.nodes[st.drag_node];
    if (w.active_tool_id_ == ToolId::LineworkEdit) {
        node.position = canvas_pos + st.drag_grab;
    } else {
        const double delta = (screen_x - st.drag_start_screen_x) * kPressurePerScreenPx;
        node.pressure = static_cast<float>(std::clamp(st.drag_start_pressure + delta,
                                                      double{kLineworkMinPressure},
                                                      double{kLineworkMaxPressure}));
    }
    CanvasRenderHandler::MarkRectDirty(w, st.drag_tx->ReplaceLineworkStroke(layer.Id(), st.drag_stroke, std::move(updated)));
}

void LineworkOps::ApplyStrokeBrush(CanvasWidget& w, Layer& layer, Vec2 pos) {
    auto& st = w.linework_state_;
    if (!st.drag_tx) {
        return;
    }
    if (w.active_tool_id_ == ToolId::LineworkEraser && st.gesture_eraser != LineworkEraserMode::WholeStroke) {
        if (st.gesture_eraser == LineworkEraserMode::Segment) {
            EraseSegmentAt(w, layer, pos);
        } else {
            CollectErased(*layer.Linework(), st.erase_works, std::exchange(st.erase_from, pos), pos,
                          LineworkEraserRadius(st, w.ViewportZoom()));   // sai na repintura
        }
        return;
    }
    const auto hit = FindStrokeAt(*layer.Linework(), pos, ScreenToCanvasDistance(w, kHitTolerancePx));
    if (!hit || std::find(st.touched.begin(), st.touched.end(), *hit) != st.touched.end()) {
        return;
    }
    st.touched.push_back(*hit);
    if (w.active_tool_id_ == ToolId::LineworkEraser) {
        CanvasRenderHandler::MarkRectDirty(w, st.drag_tx->RemoveLineworkStroke(layer.Id(), *hit));
        return;
    }
    LineworkStroke updated = *layer.Linework()->FindStroke(*hit);
    for (ControlNode& n : updated.nodes) {
        if (w.active_tool_id_ == ToolId::LineworkWeight) {
            n.weight = st.weight_px;
        } else {
            n.color = w.brush_engine_.ActiveColor();
        }
    }
    CanvasRenderHandler::MarkRectDirty(w, st.drag_tx->ReplaceLineworkStroke(layer.Id(), *hit, std::move(updated)));
}

void LineworkOps::EraseSegmentAt(CanvasWidget& w, Layer& layer, Vec2 pos) {
    const auto hit = FindSegmentAt(*layer.Linework(), pos, ScreenToCanvasDistance(w, kHitTolerancePx));
    if (!hit) {
        return;
    }
    std::vector<LineworkStroke> kept = EraseSegment(*layer.Linework()->FindStroke(hit->stroke), hit->segment);
    CanvasRenderHandler::MarkRectDirty(w, ReplaceWithPieces(*w.linework_state_.drag_tx, layer, hit->stroke, std::move(kept)));
}

const char* LineworkOps::StrokeBrushDescription(ToolId tool) {
    if (tool == ToolId::LineworkEraser) {
        return DRAW_UI_TEXT("Draw::UiText", "Linework: Eraser");
    }
    return (tool == ToolId::LineworkWeight) ? DRAW_UI_TEXT("Draw::UiText", "Linework: Weight") : DRAW_UI_TEXT("Draw::UiText", "Linework: Color");
}

void LineworkOps::EndDrag(CanvasWidget& w) {
    auto& st = w.linework_state_;
    if (st.drag_tx) {
        Finish(w, *st.drag_tx);
    }
    st.ResetDrag();
}

bool LineworkOps::IsNodeTool(ToolId t) {
    return t == ToolId::LineworkEdit || t == ToolId::LineworkPressure;
}

bool LineworkOps::IsStrokeBrushTool(ToolId t) {
    return t == ToolId::LineworkWeight || t == ToolId::LineworkColor || t == ToolId::LineworkEraser;
}

bool LineworkOps::IsPendingTool(ToolId t) {
    return t == ToolId::LineworkCurve || t == ToolId::LineworkLine;
}

} // namespace Draw
