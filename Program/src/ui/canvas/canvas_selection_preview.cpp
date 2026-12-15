#include "canvas_selection_preview.hpp"
#include "../../core/selection/selection_stroke.hpp"
#include "../../core/base/tool_category.hpp"
#include <QPainter>
#include <QPainterPathStroker>
#include <QPolygonF>
#include <algorithm>

namespace Draw {

std::optional<QPainterPath> BuildSelectionPreviewPath(const SelectionTool& tool, ToolId active_tool) {
    if (!tool.IsActive()) {
        return std::nullopt;
    }
    if (active_tool == ToolId::SelectRect) {
        const RectI r = RectI::FromPoints(tool.StartPos(), tool.CurrentPos());
        QPainterPath preview;
        preview.addRect(QRectF(r.x0, r.y0, r.Width(), r.Height()));
        return preview;
    }
    const auto& lasso = tool.LassoPoints();
    if (active_tool == ToolId::SelectLasso && lasso.size() >= 2) {
        QPolygonF poly;
        poly.reserve(static_cast<qsizetype>(lasso.size()));
        for (const auto& pt : lasso) {
            poly << QPointF(pt.x, pt.y);
        }
        QPainterPath preview;
        preview.addPolygon(poly);
        preview.closeSubpath();
        return preview;
    }
    return std::nullopt;
}

bool DrawSelectionBrushPreview(QPainter& painter, const SelectionTool& tool, ToolId active_tool,
                               const QColor& fill) {
    const std::vector<Vec2>& points = tool.BrushPoints();
    if (!tool.IsActive() || !IsSelectionBrushTool(active_tool) || points.empty()) {
        return false;
    }
    const double diameter = std::max(tool.BrushDiameter(), kMinSelectionStrokeDiameterPx);
    const QPointF start(points.front().x, points.front().y);

    // A faixa é o caminho engordado, com pontas e cantos redondos, mais o disco do primeiro ponto
    // (um clique sem arrastar). Preenchimento por "winding": onde o traço passa por cima dele mesmo
    // a cor não soma.
    QPainterPath band;
    band.setFillRule(Qt::WindingFill);
    band.addEllipse(start, diameter / 2, diameter / 2);
    if (points.size() > 1) {
        QPainterPath line(start);
        for (size_t i = 1; i < points.size(); ++i) {
            line.lineTo(points[i].x, points[i].y);
        }
        QPainterPathStroker stroker;
        stroker.setWidth(diameter);
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        band.addPath(stroker.createStroke(line));
    }
    painter.fillPath(band, fill);
    return true;
}

} // namespace Draw
