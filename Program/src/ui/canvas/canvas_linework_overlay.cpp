// Overlay das ferramentas Linework: prévia do traço em andamento, alças de nó e destaque do traço
// sob o cursor. Desenhado em coordenadas de canvas; alças e contornos com tamanho fixo em TELA.
#include "canvas_linework_handler.hpp"
#include "canvas_linework_ops.hpp"
#include "canvas_widget.hpp"
#include "../../core/linework/linework_spline.hpp"
#include <QPainterPath>

namespace Draw {

namespace {

constexpr double kNodeHandlePx = 7;
constexpr double kIdleHandlePx = 4;       // nós dos traços que não estão sob o cursor
constexpr double kCurveHandlePx = 7;
constexpr double kCutMarkPx = 7;
constexpr double kHoverHitPx = 6;
const QColor kHandleFill(20, 24, 32);
const QColor kHandleEdge(56, 189, 248);
const QColor kHandleHot(250, 204, 21);
const QColor kEraserHot(248, 113, 113);

QPainterPath PathThrough(const std::vector<LineworkSample>& samples) {
    QPainterPath path;
    if (samples.empty()) {
        return path;
    }
    path.moveTo(samples[0].position.x, samples[0].position.y);
    for (size_t i = 1; i < samples.size(); ++i) {
        path.lineTo(samples[i].position.x, samples[i].position.y);
    }
    return path;
}

QPainterPath SamplePath(const LineworkStroke& stroke) {
    return PathThrough(SampleStroke(stroke));
}

QPainterPath SegmentPath(const LineworkStroke& stroke, size_t segment) {
    std::vector<LineworkSample> samples = SampleSegment(stroke, segment);
    if (samples.empty()) {
        return SamplePath(stroke);   // pingo
    }
    LineworkSample start = samples.front();
    start.position = stroke.nodes[segment].position;
    samples.insert(samples.begin(), start);
    return PathThrough(samples);
}

QPen InkPen(Color32 color, double width) {
    return QPen(QColor(color.r, color.g, color.b, color.a), width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
}

QPen CosmeticPen(const QColor& color, int width_px) {
    QPen pen(color, width_px);
    pen.setCosmetic(true);
    return pen;
}

void DrawHandle(QPainter& p, Vec2 pos, double inv_zoom, bool hot, double side_px = kNodeHandlePx) {
    const double side = side_px * inv_zoom;
    p.setPen(CosmeticPen(hot ? kHandleHot : kHandleEdge, 1));
    p.setBrush(kHandleFill);
    p.drawRect(QRectF(pos.x - side / 2, pos.y - side / 2, side, side));
}

// As alças de curva de um nó: uma haste de cada lado, com a bolinha que se arrasta.
void DrawCurveHandles(QPainter& p, const LineworkStroke& stroke, size_t node, double inv_zoom,
                      std::optional<LineworkSide> hot) {
    const NodeHandles handles = HandlesOf(stroke, node);
    const Vec2 center = stroke.nodes[node].position;
    const double radius = kCurveHandlePx * inv_zoom / 2;
    for (const auto& [side, at] : {std::pair{LineworkSide::In, handles.in}, std::pair{LineworkSide::Out, handles.out}}) {
        if (!at) {
            continue;
        }
        p.setPen(CosmeticPen(hot == side ? kHandleHot : kHandleEdge, 1));
        p.setBrush(kHandleFill);
        p.drawLine(QPointF(center.x, center.y), QPointF(at->x, at->y));
        p.drawEllipse(QPointF(at->x, at->y), radius, radius);
    }
}

// Onde o Ctrl+clique corta: um X em cima da linha.
void DrawCutMark(QPainter& p, Vec2 pos, double inv_zoom) {
    const double arm = kCutMarkPx * inv_zoom;
    p.setPen(CosmeticPen(kEraserHot, 2));
    p.drawLine(QPointF(pos.x - arm, pos.y - arm), QPointF(pos.x + arm, pos.y + arm));
    p.drawLine(QPointF(pos.x - arm, pos.y + arm), QPointF(pos.x + arm, pos.y - arm));
}

// Edit/Pressure: os nós de todos os traços, maiores no que está sob o cursor, e o que o clique faria ali.
void DrawNodes(QPainter& p, const LineworkModel& model, const LineworkToolState& st, double inv_zoom, bool editing,
               bool cutting, bool moving) {
    const auto hot = FindNearestNode(model, st.hover, kHoverHitPx * inv_zoom);
    const auto point = editing && !st.drag_tx ? FindCurvePoint(model, st.hover, kHoverHitPx * inv_zoom) : std::nullopt;
    LineworkStrokeId focus = st.drag_tx ? st.drag_stroke : kInvalidStrokeId;
    if (!st.drag_tx && (hot || point)) {
        focus = hot ? hot->stroke : point->stroke;
    }
    const bool whole = editing && (st.moving || (moving && !st.drag_tx));
    if (const LineworkStroke* stroke = whole ? model.FindStroke(focus) : nullptr) {
        p.setPen(CosmeticPen(kHandleHot, 2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(SamplePath(*stroke));
    }
    for (const LineworkStroke& s : model.Strokes()) {
        const bool focused = s.id == focus;
        for (size_t i = 0; i < s.nodes.size(); ++i) {
            const bool dragged = st.drag_tx && !st.moving && focused && i == st.drag_node;
            const bool is_hot = dragged || (!whole && hot && hot->stroke == s.id && hot->node == i);
            DrawHandle(p, s.nodes[i].position, inv_zoom, is_hot, focused ? kNodeHandlePx : kIdleHandlePx);
        }
    }
    if (!point || hot || whole) {
        return;
    }
    if (cutting) {
        DrawCutMark(p, point->position, inv_zoom);
    } else {
        DrawHandle(p, point->position, inv_zoom, /*hot=*/true);   // o nó que o clique põe
    }
}

}  // namespace

void CanvasLineworkHandler::DrawOverlay(QPainter& painter, CanvasWidget& w) {
    const ToolId tool = w.active_tool_id_;
    if (!IsLineworkTool(tool) || !w.canvas_ || w.transform_tool_.IsActive()) {   // no Ctrl+T vale o quadro dele
        return;
    }
    const Layer* layer = w.canvas_->ActiveLayer();
    if (!layer || !layer->Linework()) {
        return;
    }
    const LineworkModel& model = *layer->Linework();
    const auto& st = w.linework_state_;
    const double inv_zoom = 1 / std::max(w.ViewportZoom(), ViewState::kMinZoom);
    const Color32 ink = w.brush_engine_.ActiveColor();

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setBrush(Qt::NoBrush);

    // Pen: o traço só é rasterizado ao soltar; até lá, prévia com a espessura real.
    if (tool == ToolId::LineworkPen && st.freehand.size() > 1) {
        QPainterPath path;
        path.moveTo(st.freehand[0].position.x, st.freehand[0].position.y);
        for (size_t i = 1; i < st.freehand.size(); ++i) {
            path.lineTo(st.freehand[i].position.x, st.freehand[i].position.y);
        }
        painter.setPen(InkPen(ink, st.weight_px));
        painter.drawPath(path);
    }

    // Curve/Line: nós clicados + segmento elástico até o cursor.
    if ((tool == ToolId::LineworkCurve || tool == ToolId::LineworkLine) && !st.pending_nodes.empty()) {
        LineworkStroke preview;
        preview.nodes = st.pending_nodes;
        const bool closing = !st.placing_from && LineworkOps::ClosesPending(w, st.hover);
        if (closing) {
            preview.is_closed = true;
        } else if (!st.placing_from) {   // com o último nó ainda apertado, o cursor puxa a curva dele
            ControlNode cursor_node = st.pending_nodes.back();
            cursor_node.position = st.hover;
            MakeAutomatic(cursor_node);
            preview.nodes.push_back(cursor_node);
        }
        preview.interpolation = (tool == ToolId::LineworkLine) ? LineworkInterpolation::Linear
                                                               : LineworkInterpolation::Smooth;
        painter.setPen(InkPen(ink, st.weight_px));
        painter.drawPath(SamplePath(preview));
        if (st.pulling) {
            // Um nó à frente só para a alça de saída, que ainda não tem para onde ir, também aparecer.
            preview.nodes.push_back(st.pending_nodes.back());
            DrawCurveHandles(painter, preview, st.pending_nodes.size() - 1, inv_zoom, LineworkSide::Out);
        }
        for (size_t i = 0; i < st.pending_nodes.size(); ++i) {
            DrawHandle(painter, st.pending_nodes[i].position, inv_zoom, closing && i == 0);
        }
    }

    if (tool == ToolId::LineworkEdit || tool == ToolId::LineworkPressure) {
        DrawNodes(painter, model, st, inv_zoom, tool == ToolId::LineworkEdit, w.held_keys_.ctrl, w.held_keys_.shift);
    }
    const LineworkStroke* selected = tool == ToolId::LineworkEdit ? LineworkOps::SelectedStroke(st, *layer) : nullptr;
    if (selected && !st.moving) {
        const auto hot = st.drag_tx ? st.drag_side : LineworkOps::HandleAt(w, *layer, st.hover);
        DrawCurveHandles(painter, *selected, st.selected->node, inv_zoom, hot);
        DrawHandle(painter, selected->nodes[st.selected->node].position, inv_zoom, /*hot=*/true);
    }

    // Weight/Color/Eraser: destaca o traço que será afetado.
    LineworkEraserMode eraser = LineworkEraserMode::WholeStroke;
    if (tool == ToolId::LineworkEraser && st.drag_tx) {
        eraser = st.gesture_eraser;
    } else if (tool == ToolId::LineworkEraser) {
        eraser = w.held_keys_.ctrl ? OtherEraserMode(st.eraser.mode) : st.eraser.mode;
    }
    if (eraser == LineworkEraserMode::UnderCursor) {
        const double radius = LineworkEraserRadius(st, w.ViewportZoom());
        painter.setPen(CosmeticPen(kEraserHot, 1));
        painter.drawEllipse(QPointF(st.hover.x, st.hover.y), radius, radius);
    } else if (eraser == LineworkEraserMode::Segment) {
        if (const auto hit = FindSegmentAt(model, st.hover, kHoverHitPx * inv_zoom)) {
            painter.setPen(CosmeticPen(kEraserHot, 2));
            painter.drawPath(SegmentPath(*model.FindStroke(hit->stroke), hit->segment));
        }
    } else if (tool == ToolId::LineworkWeight || tool == ToolId::LineworkColor || tool == ToolId::LineworkEraser) {
        if (const auto hit = FindStrokeAt(model, st.hover, kHoverHitPx * inv_zoom)) {
            painter.setPen(CosmeticPen(tool == ToolId::LineworkEraser ? kEraserHot : kHandleHot, 2));
            painter.drawPath(SamplePath(*model.FindStroke(*hit)));
        }
    }

    painter.restore();
}

} // namespace Draw
