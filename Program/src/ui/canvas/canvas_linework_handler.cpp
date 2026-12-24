#include "canvas_linework_handler.hpp"
#include "canvas_render_handler.hpp"
#include "canvas_widget.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <algorithm>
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

bool IsDragging(const CanvasPointerEvent& ev) {
    return (ev.buttons & Qt::LeftButton) || (ev.is_tablet && ev.pressure > 0);
}

// Mesa digitalizadora: pressão da caneta passada pela curva da mesa (F49), como no pincel. Mouse:
// pressão cheia (o caminho do mouse só preenche pressão quando o pincel raster está desenhando,
// então o valor dele não serve aqui).
float NodePressure(const CanvasWidget& w, const CanvasPointerEvent& ev) {
    if (!ev.is_tablet) {
        return kLineworkDefaultPressure;
    }
    return static_cast<float>(ApplyPressureCurve(w.GetInputSettings().pressure_curve, ev.pressure));
}

}  // namespace

// Acesso aos privados do CanvasWidget fica concentrado nesta classe-amiga.
class LineworkOps {
public:
    static Layer* EditableLayer(CanvasWidget& w) {
        if (!w.canvas_) {
            return nullptr;
        }
        Layer* layer = w.canvas_->ActiveLayer();
        const bool editable = layer && layer->IsLinework() && layer->IsVisible() && !layer->IsLocked();
        return editable ? layer : nullptr;
    }

    static void Finish(CanvasWidget& w, DocumentTransaction& tx) {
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

    static void CommitNewStroke(CanvasWidget& w, std::vector<ControlNode> nodes,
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

    static ControlNode NewNode(CanvasWidget& w, Vec2 pos, float pressure) {
        ControlNode n;
        n.position = pos;
        n.pressure = pressure;
        n.weight = w.linework_state_.weight_px;
        n.color = w.brush_engine_.ActiveColor();
        return n;
    }

    // ---- Pen ----
    static void FinishPen(CanvasWidget& w) {
        auto& st = w.linework_state_;
        if (st.freehand.empty()) {
            return;
        }
        auto nodes = BuildNodesFromFreehand(st.freehand, st.weight_px, w.brush_engine_.ActiveColor(),
                                            ScreenToCanvasDistance(w, kFreehandSimplifyPx));
        st.freehand.clear();
        CommitNewStroke(w, std::move(nodes), LineworkInterpolation::Smooth, DRAW_UI_TEXT("Draw::UiText", "Linework: Pen"));
    }

    // ---- Curve / Line ----
    static void AddPendingNode(CanvasWidget& w, Vec2 pos) {
        auto& nodes = w.linework_state_.pending_nodes;
        const double min_gap = ScreenToCanvasDistance(w, kDuplicateNodePx);
        if (!nodes.empty() && (nodes.back().position - pos).Length() < min_gap) {
            return;
        }
        nodes.push_back(NewNode(w, pos, kLineworkDefaultPressure));
        w.update();
    }

    static bool FinishPending(CanvasWidget& w) {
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

    // ---- Edit / Pressure (arrasto de nó) ----
    static void BeginNodeDrag(CanvasWidget& w, Layer& layer, const CanvasPointerEvent& ev) {
        auto& st = w.linework_state_;
        const auto hit = FindNearestNode(*layer.Linework(), ev.canvas_pos, ScreenToCanvasDistance(w, kHitTolerancePx));
        if (!hit) {
            return;
        }
        const bool delete_node = (w.active_tool_id_ == ToolId::LineworkEdit) && (ev.modifiers & Qt::ControlModifier);
        if (delete_node) {
            DeleteNode(w, layer, *hit);
            return;
        }
        st.drag_tx = std::make_unique<DocumentTransaction>(
            w.BeginTransaction(w.active_tool_id_ == ToolId::LineworkEdit ? DRAW_UI_TEXT("Draw::UiText", "Linework: Edit") : DRAW_UI_TEXT("Draw::UiText", "Linework: Pressure")));
        st.drag_stroke = hit->stroke;
        st.drag_node = hit->node;
        st.drag_start_screen_x = ev.screen_pos.x;
        st.drag_start_pressure = layer.Linework()->FindStroke(hit->stroke)->nodes[hit->node].pressure;
    }

    static void DeleteNode(CanvasWidget& w, Layer& layer, const NodeHit& hit) {
        LineworkStroke stroke = *layer.Linework()->FindStroke(hit.stroke);
        stroke.nodes.erase(stroke.nodes.begin() + static_cast<std::ptrdiff_t>(hit.node));
        auto tx = w.BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Linework: apagar nó"));
        const RectI dirty = (stroke.nodes.size() < kMinNodesForStroke)
            ? tx.RemoveLineworkStroke(layer.Id(), hit.stroke)
            : tx.ReplaceLineworkStroke(layer.Id(), hit.stroke, std::move(stroke));
        CanvasRenderHandler::MarkRectDirty(w, dirty);
        Finish(w, tx);
    }

    static void UpdateNodeDrag(CanvasWidget& w, Layer& layer, Vec2 canvas_pos, double screen_x) {
        auto& st = w.linework_state_;
        const LineworkStroke* current = layer.Linework()->FindStroke(st.drag_stroke);
        if (!st.drag_tx || !current || st.drag_node >= current->nodes.size()) {
            return;
        }
        LineworkStroke updated = *current;
        ControlNode& node = updated.nodes[st.drag_node];
        if (w.active_tool_id_ == ToolId::LineworkEdit) {
            node.position = canvas_pos;
        } else {
            const double delta = (screen_x - st.drag_start_screen_x) * kPressurePerScreenPx;
            node.pressure = static_cast<float>(std::clamp(st.drag_start_pressure + delta,
                                                          double{kLineworkMinPressure},
                                                          double{kLineworkMaxPressure}));
        }
        CanvasRenderHandler::MarkRectDirty(w, st.drag_tx->ReplaceLineworkStroke(layer.Id(), st.drag_stroke, std::move(updated)));
    }

    // ---- Weight / Color / Eraser (varrem traços sob o cursor) ----
    static void ApplyStrokeBrush(CanvasWidget& w, Layer& layer, Vec2 pos) {
        auto& st = w.linework_state_;
        if (!st.drag_tx) {
            return;
        }
        if (w.active_tool_id_ == ToolId::LineworkEraser && st.erase_segment) {
            EraseSegmentAt(w, layer, pos);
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

    // O primeiro pedaço que sobra fica no lugar do traço; o segundo entra como traço novo, por cima.
    static void EraseSegmentAt(CanvasWidget& w, Layer& layer, Vec2 pos) {
        DocumentTransaction& tx = *w.linework_state_.drag_tx;
        const auto hit = FindSegmentAt(*layer.Linework(), pos, ScreenToCanvasDistance(w, kHitTolerancePx));
        if (!hit) {
            return;
        }
        std::vector<LineworkStroke> kept = EraseSegment(*layer.Linework()->FindStroke(hit->stroke), hit->segment);
        const RectI dirty = kept.empty()
            ? tx.RemoveLineworkStroke(layer.Id(), hit->stroke)
            : tx.ReplaceLineworkStroke(layer.Id(), hit->stroke, std::move(kept.front()));
        CanvasRenderHandler::MarkRectDirty(w, dirty);
        if (kept.size() > 1) {
            tx.AddLineworkStroke(layer.Id(), std::move(kept.back()));   // cabe na área do traço inteiro
        }
    }

    static const char* StrokeBrushDescription(ToolId tool) {
        if (tool == ToolId::LineworkEraser) {
            return DRAW_UI_TEXT("Draw::UiText", "Linework: Eraser");
        }
        return (tool == ToolId::LineworkWeight) ? DRAW_UI_TEXT("Draw::UiText", "Linework: Weight") : DRAW_UI_TEXT("Draw::UiText", "Linework: Color");
    }

    static void EndDrag(CanvasWidget& w) {
        auto& st = w.linework_state_;
        if (st.drag_tx) {
            Finish(w, *st.drag_tx);
        }
        st.ResetDrag();
    }

    static bool IsNodeTool(ToolId t) {
        return t == ToolId::LineworkEdit || t == ToolId::LineworkPressure;
    }
    static bool IsStrokeBrushTool(ToolId t) {
        return t == ToolId::LineworkWeight || t == ToolId::LineworkColor || t == ToolId::LineworkEraser;
    }
    static bool IsPendingTool(ToolId t) {
        return t == ToolId::LineworkCurve || t == ToolId::LineworkLine;
    }
};

bool CanvasLineworkHandler::HandlePress(CanvasWidget& w, const CanvasPointerEvent& ev) {
    const ToolId tool = w.active_tool_id_;
    if (!IsLineworkTool(tool)) {
        return false;
    }
    Layer* layer = LineworkOps::EditableLayer(w);
    if (!layer) {
        return true;   // ferramenta vetorial fora de camada Linework editável: não faz nada
    }
    auto& st = w.linework_state_;
    st.hover = ev.canvas_pos;

    if (tool == ToolId::LineworkPen) {
        st.freehand.clear();
        st.freehand.push_back({ev.canvas_pos, NodePressure(w, ev)});
    } else if (LineworkOps::IsPendingTool(tool)) {
        LineworkOps::AddPendingNode(w, ev.canvas_pos);
    } else if (LineworkOps::IsNodeTool(tool)) {
        LineworkOps::BeginNodeDrag(w, *layer, ev);
    } else if (LineworkOps::IsStrokeBrushTool(tool)) {
        st.drag_tx = std::make_unique<DocumentTransaction>(
            w.BeginTransaction(LineworkOps::StrokeBrushDescription(tool)));
        LineworkOps::ApplyStrokeBrush(w, *layer, ev.canvas_pos);
    }
    w.update();
    return true;
}

bool CanvasLineworkHandler::HandleMove(CanvasWidget& w, const CanvasPointerEvent& ev) {
    const ToolId tool = w.active_tool_id_;
    if (!IsLineworkTool(tool)) {
        return false;
    }
    auto& st = w.linework_state_;
    st.hover = ev.canvas_pos;
    Layer* layer = LineworkOps::EditableLayer(w);
    if (layer && IsDragging(ev)) {
        if (tool == ToolId::LineworkPen && !st.freehand.empty()) {
            st.freehand.push_back({ev.canvas_pos, NodePressure(w, ev)});
        } else if (LineworkOps::IsNodeTool(tool)) {
            st.pending_drag = LineworkToolState::PendingDrag{ev.canvas_pos, ev.screen_pos.x};   // sai na repintura (ApplyPendingDrag)
        } else if (LineworkOps::IsStrokeBrushTool(tool)) {
            LineworkOps::ApplyStrokeBrush(w, *layer, ev.canvas_pos);
        }
    }
    w.update();
    return true;
}

void CanvasLineworkHandler::ApplyPendingDrag(CanvasWidget& w) {
    const auto pending = std::exchange(w.linework_state_.pending_drag, std::nullopt);
    Layer* layer = pending ? LineworkOps::EditableLayer(w) : nullptr;
    if (layer) {
        LineworkOps::UpdateNodeDrag(w, *layer, pending->canvas_pos, pending->screen_x);
    }
}

bool CanvasLineworkHandler::HandleRelease(CanvasWidget& w, const CanvasPointerEvent& ev) {
    const ToolId tool = w.active_tool_id_;
    if (!IsLineworkTool(tool)) {
        return false;
    }
    w.linework_state_.hover = ev.canvas_pos;
    if (tool == ToolId::LineworkPen) {
        LineworkOps::FinishPen(w);
    } else if (!LineworkOps::IsPendingTool(tool)) {
        ApplyPendingDrag(w);
        LineworkOps::EndDrag(w);
    }
    w.update();
    return true;
}

bool CanvasLineworkHandler::HandleDoubleClick(CanvasWidget& w) {
    if (!LineworkOps::IsPendingTool(w.active_tool_id_)) {
        return false;
    }
    return LineworkOps::FinishPending(w);
}

bool CanvasLineworkHandler::HandleKey(CanvasWidget& w, int key) {
    if (!IsLineworkTool(w.active_tool_id_)) {
        return false;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        return LineworkOps::FinishPending(w);
    }
    if (key == Qt::Key_Escape) {
        const bool had_work = !w.linework_state_.pending_nodes.empty() || !w.linework_state_.freehand.empty() ||
                              w.linework_state_.drag_tx;
        Cancel(w);
        return had_work;
    }
    return false;
}

bool CanvasLineworkHandler::UndoPendingNode(CanvasWidget& w) {
    auto& nodes = w.linework_state_.pending_nodes;
    if (nodes.empty()) {
        return false;
    }
    nodes.pop_back();
    w.update();
    return true;
}

void CanvasLineworkHandler::Cancel(CanvasWidget& w) {
    auto& st = w.linework_state_;
    st.freehand.clear();
    st.pending_nodes.clear();
    if (st.drag_tx) {
        // Sem Commit: o destrutor da transação faz rollback e re-rasteriza a área afetada.
        st.ResetDrag();
        w.RecompositeAll();
    }
    w.update();
}

} // namespace Draw
