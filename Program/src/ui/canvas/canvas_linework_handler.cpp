#include "canvas_linework_handler.hpp"
#include "canvas_linework_ops.hpp"
#include "canvas_render_handler.hpp"
#include <optional>
#include <utility>

namespace Draw {

namespace {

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

} // namespace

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
        LineworkOps::PressPending(w, ev);
    } else if (LineworkOps::IsNodeTool(tool)) {
        const bool twice = tool == ToolId::LineworkEdit && LineworkOps::TakePenDoubleTap(w, ev) && !ev.modifiers;
        if (!twice || !LineworkOps::ToggleCorner(w, *layer, ev.canvas_pos)) {
            LineworkOps::BeginNodeDrag(w, *layer, ev);
        }
    } else if (LineworkOps::IsStrokeBrushTool(tool)) {
        st.drag_tx = std::make_unique<DocumentTransaction>(
            w.BeginTransaction(LineworkOps::StrokeBrushDescription(tool)));
        st.erase_from = ev.canvas_pos;
        st.gesture_eraser = (ev.modifiers & Qt::ControlModifier) ? OtherEraserMode(st.eraser.mode) : st.eraser.mode;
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
        } else if (LineworkOps::IsPendingTool(tool)) {
            LineworkOps::PullPending(w, ev);
        } else if (LineworkOps::IsNodeTool(tool)) {
            st.pending_drag = LineworkToolState::PendingDrag{ev.canvas_pos, ev.screen_pos};   // sai na repintura (ApplyPendingDrag)
        } else if (LineworkOps::IsStrokeBrushTool(tool)) {
            LineworkOps::ApplyStrokeBrush(w, *layer, ev.canvas_pos);
        }
    }
    w.update();
    return true;
}

void CanvasLineworkHandler::ApplyPendingDrag(CanvasWidget& w) {
    auto& st = w.linework_state_;
    const auto pending = std::exchange(st.pending_drag, std::nullopt);
    if (!pending && st.erase_works.empty()) {
        return;
    }
    Layer* layer = LineworkOps::EditableLayer(w);
    if (!layer) {
        return;
    }
    if (pending) {
        LineworkOps::UpdateNodeDrag(w, *layer, pending->canvas_pos, pending->screen_pos);
    }
    if (st.drag_tx && !st.erase_works.empty()) {
        CanvasRenderHandler::MarkRectDirty(w, ApplyErased(*st.drag_tx, *layer, st.erase_works));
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
    } else if (LineworkOps::IsPendingTool(tool)) {
        w.linework_state_.EndPlacing();
    } else {
        ApplyPendingDrag(w);
        LineworkOps::EndDrag(w);
    }
    w.update();
    return true;
}

bool CanvasLineworkHandler::HandleDoubleClick(CanvasWidget& w, Qt::KeyboardModifiers modifiers) {
    if (LineworkOps::IsPendingTool(w.active_tool_id_)) {
        LineworkOps::FinishPending(w);
        return true;   // mesmo sem nada em andamento: senão o segundo clique começaria outro traço
    }
    Layer* layer = w.active_tool_id_ == ToolId::LineworkEdit ? LineworkOps::EditableLayer(w) : nullptr;
    return layer && !modifiers && LineworkOps::ToggleCorner(w, *layer, w.linework_state_.hover);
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
                              w.linework_state_.drag_tx || w.linework_state_.selected;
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
    w.linework_state_.EndPlacing();
    w.update();
    return true;
}

void CanvasLineworkHandler::Cancel(CanvasWidget& w) {
    auto& st = w.linework_state_;
    st.freehand.clear();
    st.pending_nodes.clear();
    st.EndPlacing();
    st.last_tap.reset();
    st.selected.reset();
    if (st.drag_tx) {
        // Sem Commit: o destrutor da transação faz rollback e re-rasteriza a área afetada.
        st.ResetDrag();
        w.RecompositeAll();
    }
    w.update();
}

} // namespace Draw
