// Criar e ajustar curvas: os nós de Curve/Line em andamento e as alças de curva do Edit.
#include "canvas_linework_ops.hpp"
#include "canvas_render_handler.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <QGuiApplication>
#include <QStyleHints>
#include <algorithm>
#include <utility>

namespace Draw {

namespace {

// Pixels de TELA.
constexpr double kDuplicateNodePx = 2;
constexpr double kCurvePullStartPx = 8;    // menos que isto é tremida da mão, não puxão
constexpr double kPenDoubleTapPx = 16;     // a caneta não volta ao mesmo lugar com a precisão do mouse
constexpr size_t kMinNodesForStroke = 2;
constexpr size_t kMinNodesToClose = 3;

} // namespace

bool LineworkOps::TakePenDoubleTap(CanvasWidget& w, const CanvasPointerEvent& ev) {
    if (!ev.is_tablet) {
        return false;   // o duplo clique do mouse já vem pronto do Qt
    }
    auto& last = w.linework_state_.last_tap;
    const auto previous = std::exchange(last, LineworkToolState::Tap{ev.screen_pos, ev.timestamp});
    if (!previous) {
        return false;
    }
    const double elapsed_ms = ev.timestamp - previous->time_ms;
    return elapsed_ms >= 0 && elapsed_ms <= QGuiApplication::styleHints()->mouseDoubleClickInterval() &&
           (ev.screen_pos - previous->screen_pos).Length() <= kPenDoubleTapPx;
}

bool LineworkOps::ClosesPending(const CanvasWidget& w, Vec2 pos) {
    const auto& nodes = w.linework_state_.pending_nodes;
    return nodes.size() >= kMinNodesToClose &&
           (nodes.front().position - pos).Length() <= ScreenToCanvasDistance(w, kHitTolerancePx);
}

void LineworkOps::PressPending(CanvasWidget& w, const CanvasPointerEvent& ev) {
    auto& st = w.linework_state_;
    if (TakePenDoubleTap(w, ev)) {
        FinishPending(w);   // o primeiro toque já pôs o nó; depois de fechar no primeiro nó, não sobra nada
        return;
    }
    if (ClosesPending(w, ev.canvas_pos)) {
        FinishPending(w, /*closed=*/true);
        return;
    }
    AddPendingNode(w, ev.canvas_pos);
    st.placing_from = ev.screen_pos;
}

void LineworkOps::PullPending(CanvasWidget& w, const CanvasPointerEvent& ev) {
    auto& st = w.linework_state_;
    if (!st.placing_from || st.pending_nodes.empty() || w.active_tool_id_ != ToolId::LineworkCurve) {
        return;
    }
    if (!st.pulling && (ev.screen_pos - *st.placing_from).Length() < kCurvePullStartPx) {
        return;
    }
    st.pulling = true;
    PullHandles(st.pending_nodes.back(), ev.canvas_pos);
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

bool LineworkOps::FinishPending(CanvasWidget& w, bool closed) {
    auto& st = w.linework_state_;
    st.EndPlacing();
    if (st.pending_nodes.empty()) {
        return false;
    }
    LineworkStroke stroke;
    stroke.nodes = std::exchange(st.pending_nodes, {});
    stroke.is_closed = closed;
    if (stroke.nodes.size() >= kMinNodesForStroke) {
        const bool line = (w.active_tool_id_ == ToolId::LineworkLine);
        stroke.interpolation = line ? LineworkInterpolation::Linear : LineworkInterpolation::Smooth;
        CommitNewStroke(w, std::move(stroke),
                        line ? DRAW_UI_TEXT("Draw::UiText", "Linework: Line") : DRAW_UI_TEXT("Draw::UiText", "Linework: Curve"));
    }
    w.update();
    return true;
}

// ---- Alças do nó escolhido (Edit) ----

const LineworkStroke* LineworkOps::SelectedStroke(const LineworkToolState& st, const Layer& layer) {
    if (!st.selected || st.selected->layer_id != layer.Id() || !layer.Linework()) {
        return nullptr;
    }
    const LineworkStroke* stroke = layer.Linework()->FindStroke(st.selected->stroke);
    return stroke && st.selected->node < stroke->nodes.size() ? stroke : nullptr;
}

std::optional<LineworkSide> LineworkOps::HandleAt(const CanvasWidget& w, const Layer& layer, Vec2 pos) {
    const auto& st = w.linework_state_;
    const LineworkStroke* stroke = SelectedStroke(st, layer);
    if (!stroke) {
        return std::nullopt;
    }
    const NodeHandles handles = HandlesOf(*stroke, st.selected->node);
    // Alça encolhida em cima do nó: ali quem se pega é o nó.
    double nearest = std::min(ScreenToCanvasDistance(w, kHitTolerancePx),
                              (stroke->nodes[st.selected->node].position - pos).Length());
    std::optional<LineworkSide> side;
    for (const auto& [candidate, at] : {std::pair{LineworkSide::In, handles.in}, std::pair{LineworkSide::Out, handles.out}}) {
        const double distance = at ? (*at - pos).Length() : nearest;
        if (distance < nearest) {
            nearest = distance;
            side = candidate;
        }
    }
    return side;
}

void LineworkOps::BeginHandleDrag(CanvasWidget& w, Layer& layer, LineworkSide side, const CanvasPointerEvent& ev) {
    auto& st = w.linework_state_;
    const LineworkStroke& stroke = *SelectedStroke(st, layer);
    const NodeHandles handles = HandlesOf(stroke, st.selected->node);
    OpenDrag(w);
    st.drag_stroke = st.selected->stroke;
    st.drag_node = st.selected->node;
    st.drag_side = side;
    st.drag_grab = (side == LineworkSide::In ? *handles.in : *handles.out) - ev.canvas_pos;
    st.drag_smooth = !(ev.modifiers & Qt::ControlModifier) && IsSmoothNode(stroke, st.drag_node);
}

bool LineworkOps::ToggleCorner(CanvasWidget& w, Layer& layer, Vec2 pos) {
    const auto& st = w.linework_state_;
    const LineworkStroke* current = SelectedStroke(st, layer);
    const auto hit = FindNearestNode(*layer.Linework(), pos, ScreenToCanvasDistance(w, kHitTolerancePx));
    if (!current || !hit || hit->stroke != current->id || hit->node != st.selected->node ||
        current->interpolation == LineworkInterpolation::Linear) {
        return false;
    }
    LineworkStroke updated = *current;
    ControlNode& node = updated.nodes[hit->node];
    if (IsSmoothNode(updated, hit->node)) {
        MakeCorner(updated, hit->node);
    } else {
        MakeAutomatic(node);
    }
    if (SameNode(node, current->nodes[hit->node])) {
        return true;   // ponta: não há o que quebrar
    }
    auto tx = w.BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Linework: quina ou curva"));
    CanvasRenderHandler::MarkRectDirty(w, tx.ReplaceLineworkStroke(layer.Id(), hit->stroke, std::move(updated)));
    Finish(w, tx);
    return true;
}

} // namespace Draw
