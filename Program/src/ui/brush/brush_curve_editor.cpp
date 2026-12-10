#include "brush_curve_editor.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kMarginPx = 10;
constexpr int kPointRadiusPx = 5;
constexpr int kHitRadiusPx = 9;
constexpr int kGridDivisions = 4;
constexpr int kPlotSamples = 64;   // a curva é desenhada amostrando (o mesmo EvaluateCurve do motor)
constexpr int kHintSidePx = 260;
constexpr int kMinSidePx = 140;

} // namespace

BrushCurveEditor::BrushCurveEditor(QWidget* parent) : QWidget(parent) {
    setMouseTracking(false);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void BrushCurveEditor::SetCurve(const std::vector<CurvePoint>& curve) {
    curve_ = curve;
    dragging_ = -1;
    update();
}

QSize BrushCurveEditor::sizeHint() const {
    return {kHintSidePx, kHintSidePx};
}

QSize BrushCurveEditor::minimumSizeHint() const {
    return {kMinSidePx, kMinSidePx};
}

QRectF BrushCurveEditor::PlotRect() const {
    return QRectF(rect()).adjusted(kMarginPx, kMarginPx, -kMarginPx, -kMarginPx);
}

QPointF BrushCurveEditor::ToScreen(CurvePoint p) const {
    const QRectF r = PlotRect();
    return {r.left() + p.x * r.width(), r.bottom() - p.y * r.height()};
}

CurvePoint BrushCurveEditor::FromScreen(QPointF pos) const {
    const QRectF r = PlotRect();
    return {std::clamp<double>((pos.x() - r.left()) / r.width(), 0, 1),
            std::clamp<double>((r.bottom() - pos.y()) / r.height(), 0, 1)};
}

int BrushCurveEditor::PointAt(QPointF pos) const {
    int best = -1;
    double best_d2 = kHitRadiusPx * kHitRadiusPx;
    for (size_t i = 0; i < curve_.size(); ++i) {
        const QPointF d = ToScreen(curve_[i]) - pos;
        const double d2 = QPointF::dotProduct(d, d);
        if (d2 <= best_d2) {
            best_d2 = d2;
            best = static_cast<int>(i);
        }
    }
    return best;
}

void BrushCurveEditor::MovePoint(int index, QPointF pos) {
    CurvePoint p = FromScreen(pos);
    const size_t i = static_cast<size_t>(index);
    if (i == 0) {
        p.x = 0;
    } else if (i + 1 == curve_.size()) {
        p.x = 1;
    } else {
        p.x = std::clamp(p.x, curve_[i - 1].x, curve_[i + 1].x);   // fica entre os vizinhos
    }
    if (p == curve_[i]) {
        return;
    }
    curve_[i] = p;
    update();
    emit curveChanged(curve_);
}

void BrushCurveEditor::mousePressEvent(QMouseEvent* event) {
    const QPointF pos = event->position();
    const int hit = PointAt(pos);
    if (event->button() == Qt::RightButton) {
        const bool inner = hit > 0 && hit + 1 < static_cast<int>(curve_.size());
        if (inner && curve_.size() > kMinCurvePoints) {
            curve_.erase(curve_.begin() + hit);
            update();
            emit curveChanged(curve_);
        }
        return;
    }
    if (event->button() != Qt::LeftButton) {
        return;
    }
    if (hit >= 0) {
        dragging_ = hit;
        return;
    }
    if (curve_.size() >= kMaxCurvePoints) {
        return;
    }
    const CurvePoint p = FromScreen(pos);
    const auto at = std::upper_bound(curve_.begin(), curve_.end(), p.x,
                                     [](double x, const CurvePoint& q) { return x < q.x; });
    if (at == curve_.begin() || at == curve_.end()) {
        return;   // as pontas ficam em x = 0 e x = 1
    }
    const auto index = at - curve_.begin();   // antes do insert (que pode realocar)
    curve_.insert(at, p);
    dragging_ = static_cast<int>(index);
    update();
    emit curveChanged(curve_);
}

void BrushCurveEditor::mouseMoveEvent(QMouseEvent* event) {
    if (dragging_ >= 0) {
        MovePoint(dragging_, event->position());
    }
}

void BrushCurveEditor::mouseReleaseEvent(QMouseEvent*) {
    dragging_ = -1;
}

void BrushCurveEditor::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF r = PlotRect();
    painter.fillRect(r, palette().base());
    painter.setPen(QPen(palette().mid().color(), 1, Qt::DotLine));
    for (int k = 1; k < kGridDivisions; ++k) {
        const double t = static_cast<double>(k) / kGridDivisions;
        painter.drawLine(QPointF(r.left() + t * r.width(), r.top()), QPointF(r.left() + t * r.width(), r.bottom()));
        painter.drawLine(QPointF(r.left(), r.top() + t * r.height()), QPointF(r.right(), r.top() + t * r.height()));
    }
    painter.setPen(QPen(palette().mid().color(), 1));
    painter.drawRect(r);

    QPainterPath path;
    for (int s = 0; s <= kPlotSamples; ++s) {
        const double x = static_cast<double>(s) / kPlotSamples;
        const QPointF at = ToScreen({x, EvaluateCurve(curve_, x)});
        s == 0 ? path.moveTo(at) : path.lineTo(at);
    }
    painter.setPen(QPen(palette().highlight().color(), 2));
    painter.drawPath(path);

    painter.setPen(QPen(palette().text().color(), 1));
    painter.setBrush(palette().highlight());
    for (const CurvePoint& p : curve_) {
        painter.drawEllipse(ToScreen(p), kPointRadiusPx, kPointRadiusPx);
    }
}

} // namespace Draw
