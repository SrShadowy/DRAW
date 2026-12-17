#include "transform_overlay.hpp"
#include "transform_tool.hpp"
#include <QPolygonF>
#include <QTransform>
#include <cmath>
#include <algorithm>

namespace Draw {

int TransformOverlay::GetCornerIndex(TransformHandle handle) {
    switch (handle) {
    case TransformHandle::TopLeft:
        return 0;
    case TransformHandle::TopRight:
        return 1;
    case TransformHandle::BottomRight:
        return 2;
    case TransformHandle::BottomLeft:
        return 3;
    default:
        return -1;
    }
}

std::pair<int, int> TransformOverlay::GetEdgeIndices(TransformHandle handle) {
    switch (handle) {
    case TransformHandle::Top:
        return {0, 1};
    case TransformHandle::Bottom:
        return {3, 2};
    case TransformHandle::Right:
        return {1, 2};
    case TransformHandle::Left:
        return {0, 3};
    default:
        return {-1, -1};
    }
}

namespace {

// Quantos px de canvas valem 1 px de tela.
[[nodiscard]] double CanvasPerScreenPx(double view_zoom) noexcept {
    return 1 / std::max(view_zoom, kTransformMinViewZoom);
}

} // namespace

QRectF TransformOverlay::GetHandleRect(TransformHandle handle, const QPointF corners[4], double view_zoom) {
    const double unit = CanvasPerScreenPx(view_zoom);
    const double kSize = kTransformHandleSizePx * unit;
    if (handle == TransformHandle::Rotate) {
        QPointF dir = (corners[0] + corners[1]) * 0.5 - (corners[3] + corners[2]) * 0.5;
        double len = std::hypot(dir.x(), dir.y());
        dir = (len > 0.001) ? (dir / len) : QPointF(0, -1);
        QPointF p = (corners[0] + corners[1]) * 0.5 + dir * (kTransformRotateStemPx * unit);
        return QRectF(p.x() - kSize * 0.5, p.y() - kSize * 0.5, kSize, kSize);
    }

    int c_idx = GetCornerIndex(handle);
    if (c_idx >= 0) {
        return QRectF(corners[c_idx].x() - kSize * 0.5, corners[c_idx].y() - kSize * 0.5, kSize, kSize);
    }

    auto [e1, e2] = GetEdgeIndices(handle);
    if (e1 >= 0) {
        QPointF ep = (corners[e1] + corners[e2]) * 0.5;
        return QRectF(ep.x() - kSize * 0.5, ep.y() - kSize * 0.5, kSize, kSize);
    }

    return QRectF();
}

TransformHandle TransformOverlay::HitTest(Vec2 pos, const QPointF corners[4], double view_zoom) {
    const double unit = CanvasPerScreenPx(view_zoom);
    const double rotate_margin = kTransformRotateHitMarginPx * unit;
    const double corner_radius = kTransformCornerHitRadiusPx * unit;
    const double ring_radius = kTransformRotateRingRadiusPx * unit;
    const double edge_margin = kTransformEdgeHitMarginPx * unit;
    QPointF pt(pos.x, pos.y);
    const TransformHandle kCorners[] = {
        TransformHandle::TopLeft, TransformHandle::TopRight,
        TransformHandle::BottomRight, TransformHandle::BottomLeft
    };
    const TransformHandle kEdges[] = {
        TransformHandle::Top, TransformHandle::Bottom,
        TransformHandle::Left, TransformHandle::Right
    };

    const QRectF rotate_rect = GetHandleRect(TransformHandle::Rotate, corners, view_zoom);
    if (rotate_rect.adjusted(-rotate_margin, -rotate_margin, rotate_margin, rotate_margin).contains(pt)) {
        return TransformHandle::Rotate;
    }

    for (int i = 0; i < 4; ++i) {
        double d = std::hypot(pt.x() - corners[i].x(), pt.y() - corners[i].y());
        if (d <= corner_radius) {
            return kCorners[i];
        }
    }

    for (auto h : kEdges) {
        const QRectF edge_rect = GetHandleRect(h, corners, view_zoom);
        if (edge_rect.adjusted(-edge_margin, -edge_margin, edge_margin, edge_margin).contains(pt)) {
            return h;
        }
    }

    for (int i = 0; i < 4; ++i) {
        double d = std::hypot(pt.x() - corners[i].x(), pt.y() - corners[i].y());
        if (d > corner_radius && d <= ring_radius) {
            return TransformHandle::Rotate;
        }
    }

    QPolygonF quad({corners[0], corners[1], corners[2], corners[3]});
    if (quad.containsPoint(pt, Qt::OddEvenFill)) {
        return TransformHandle::Move;
    }

    return TransformHandle::None;
}

Qt::CursorShape TransformOverlay::GetCursor(TransformHandle handle, TransformMode mode) {
    switch (handle) {
    case TransformHandle::Rotate:
        return Qt::CrossCursor;
    case TransformHandle::Move:
        return Qt::SizeAllCursor;
    case TransformHandle::TopLeft:
    case TransformHandle::BottomRight:
        return Qt::SizeFDiagCursor;
    case TransformHandle::TopRight:
    case TransformHandle::BottomLeft:
        return Qt::SizeBDiagCursor;
    case TransformHandle::Top:
    case TransformHandle::Bottom:
        return (mode == TransformMode::Skew) ? Qt::SizeHorCursor : Qt::SizeVerCursor;
    case TransformHandle::Left:
    case TransformHandle::Right:
        return (mode == TransformMode::Skew) ? Qt::SizeVerCursor : Qt::SizeHorCursor;
    default:
        return Qt::ArrowCursor;
    }
}

void TransformOverlay::Draw(QPainter& painter,
                            bool is_active,
                            const QImage& captured_image,
                            const QPointF corners[4],
                            const QRectF& dst_rect,
                            bool is_distorted,
                            const std::function<QRectF(TransformHandle)>& get_handle_rect_fn) {
    if (!is_active) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QPolygonF src_quad;
    src_quad << QPointF(0, 0)
             << QPointF(captured_image.width(), 0)
             << QPointF(captured_image.width(), captured_image.height())
             << QPointF(0, captured_image.height());

    QPolygonF dst_quad;
    dst_quad << corners[0] << corners[1] << corners[2] << corners[3];

    QTransform xf;
    if (is_distorted && QTransform::quadToQuad(src_quad, dst_quad, xf)) {
        painter.save();
        painter.setTransform(xf, true);
        painter.drawImage(0, 0, captured_image);
        painter.restore();
    } else if (!captured_image.isNull()) {
        painter.drawImage(dst_rect, captured_image);
    }

    // Canetas cosméticas: a espessura e o tracejado são em px de tela, iguais em qualquer zoom.
    const auto screen_pen = [](const QColor& color, Qt::PenStyle style) {
        QPen pen(color, kTransformFramePenPx, style);
        pen.setCosmetic(true);
        return pen;
    };

    // Contorno do polígono / retângulo
    painter.setPen(screen_pen(QColor(0, 160, 255), Qt::DashLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawPolygon(dst_quad);

    // Haste e botão circular de rotação superior (Clip Studio Paint & SAI 2)
    QPointF top_mid = (corners[0] + corners[1]) * 0.5;
    QRectF rot_rect = get_handle_rect_fn(TransformHandle::Rotate);
    painter.setPen(screen_pen(QColor(56, 189, 248), Qt::SolidLine));
    painter.drawLine(top_mid, rot_rect.center());
    painter.setBrush(QColor(56, 189, 248));
    painter.drawEllipse(rot_rect);

    // Alças de controle nos vértices e arestas
    painter.setPen(screen_pen(QColor(0, 120, 215), Qt::SolidLine));
    painter.setBrush(Qt::white);

    const TransformHandle kHandles[] = {
        TransformHandle::TopLeft,
        TransformHandle::TopRight,
        TransformHandle::BottomRight,
        TransformHandle::BottomLeft,
        TransformHandle::Top,
        TransformHandle::Bottom,
        TransformHandle::Left,
        TransformHandle::Right
    };

    for (auto h : kHandles) {
        QRectF r = get_handle_rect_fn(h);
        painter.drawRect(r);
    }

    painter.restore();
}

} // namespace Draw
