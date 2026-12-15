#include "brush_test_pad_widget.hpp"
#include "../qt_bridge/brush_tip_qt_adapter.hpp"
#include "../../brush/brush_tip.hpp"
#include "../../core/base/types.hpp"
#include <QPainter>
#include <QMouseEvent>
#include <cmath>
#include <algorithm>

namespace Draw {

BrushTestPadWidget::BrushTestPadWidget(QWidget* parent)
    : QWidget(parent) {
    setMinimumSize(220, 130);
    canvas_ = QImage(260, 150, QImage::Format_ARGB32_Premultiplied);
    Clear();
}

void BrushTestPadWidget::Clear() {
    canvas_.fill(QColor(245, 247, 250));
    update();
}

void BrushTestPadWidget::SetParams(const BrushParams& params) {
    params_ = params;
    update();
}

void BrushTestPadWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.drawImage(0, 0, canvas_.scaled(size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    p.setPen(QColor(60, 68, 86));
    p.drawRect(0, 0, width() - 1, height() - 1);
}

void BrushTestPadWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        is_drawing_ = true;
        last_pos_ = event->position();
        pending_distance_ = 0.0;
        StrokePoint first;
        first.pos = Vec2(last_pos_.x(), last_pos_.y());
        rng_ = DabRng(StrokeSeed(first));
        sketch_points_.clear();
        RenderDab(last_pos_, QPointF(1, 0));
        update();
    }
}

void BrushTestPadWidget::mouseMoveEvent(QMouseEvent* event) {
    if (!is_drawing_) {
        return;
    }

    QPointF current = event->position();
    QPointF delta = current - last_pos_;
    double dist = std::hypot(delta.x(), delta.y());
    if (dist < 0.5) {
        return;
    }

    double spacing_px = std::max(1.0, params_.size * std::max(0.02, params_.spacing));
    pending_distance_ += dist;

    QPointF dir = delta / dist;
    while (pending_distance_ >= spacing_px) {
        last_pos_ += dir * spacing_px;
        RenderDab(last_pos_, dir);
        pending_distance_ -= spacing_px;
    }

    update();
}

void BrushTestPadWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        is_drawing_ = false;
    }
}

void BrushTestPadWidget::resizeEvent(QResizeEvent* event) {
    if (width() > canvas_.width() || height() > canvas_.height()) {
        QImage new_canvas(std::max(width(), canvas_.width()), std::max(height(), canvas_.height()), QImage::Format_ARGB32_Premultiplied);
        new_canvas.fill(QColor(245, 247, 250));
        QPainter p(&new_canvas);
        p.drawImage(0, 0, canvas_);
        canvas_ = std::move(new_canvas);
    }
    QWidget::resizeEvent(event);
}

// F17: o mesmo sorteio do motor (DrawDabVariation), para a prévia mostrar a variação.
void BrushTestPadWidget::RenderDab(const QPointF& pos, const QPointF& dir_vec) {
    if (params_.sketch) {
        RenderSketch(pos);
        return;
    }
    if (!HasDabVariation(params_)) {
        RenderOneDab(pos, dir_vec, DabVariation{});
        return;
    }
    const int count = DabCountOf(params_);
    for (int i = 0; i < count; ++i) {
        RenderOneDab(pos, dir_vec, DrawDabVariation(rng_, params_, params_.size));
    }
}

// F18: prévia do modo Sketch com QPainter (mesmo contrato de brush_engine_sketch.cpp).
void BrushTestPadWidget::RenderSketch(const QPointF& pos) {
    QPainter p(&canvas_);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(30, 36, 50), params_.sketch_line_width, Qt::SolidLine, Qt::RoundCap));
    if (params_.sketch_link_previous && !sketch_points_.empty()) {
        p.drawLine(sketch_points_.back(), pos);
    }
    const double radius = params_.size / 2;
    for (const QPointF& old : sketch_points_) {
        const QPointF d = old - pos;
        if (d.x() * d.x() + d.y() * d.y() >= radius * radius) continue;
        if (rng_.Unit() >= params_.sketch_density) continue;
        const QPointF shift = d * params_.sketch_offset;
        p.drawLine(pos + shift, params_.sketch_magnetify ? old - shift : pos - shift);
    }
    sketch_points_.push_back(pos);
}

void BrushTestPadWidget::RenderOneDab(const QPointF& pos, const QPointF& dir_vec, const DabVariation& variation) {
    QPainter p(&canvas_);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    double r = std::max(1.0, params_.size * 0.5) * variation.size_scale;
    double deg = params_.tip_angle_deg + RadToDeg(variation.angle_rad);
    if (params_.follow_direction) {
        deg += RadToDeg(std::atan2(dir_vec.y(), dir_vec.x()));
    }

    p.save();
    p.translate(pos + QPointF(variation.offset.x, variation.offset.y));
    p.rotate(deg);
    p.scale(1.0, std::clamp(params_.roundness, 0.1, 1.0));

    const bool animated = params_.tip_frames.size() > 1 && params_.tip_frames[variation.frame];
    const BrushTip* tip = animated ? params_.tip_frames[variation.frame].get() : params_.custom_tip.get();
    if (tip) {
        QImage tip_img = BrushTipToQImage(*tip);
        if (!tip_img.isNull()) {
            p.setOpacity(std::clamp(params_.density, 0.05, 1.0) * variation.alpha_scale);
            p.drawImage(QRectF(-r, -r, 2.0 * r, 2.0 * r), tip_img);
        }
    } else {
        QRadialGradient grad(0, 0, r);
        QColor col(30, 36, 50, static_cast<int>(params_.density * variation.alpha_scale * 255));
        grad.setColorAt(0.0, col);
        grad.setColorAt(std::clamp(params_.hardness, 0.0, 0.99), col);
        grad.setColorAt(1.0, QColor(30, 36, 50, 0));

        p.setPen(Qt::NoPen);
        p.setBrush(grad);
        p.drawEllipse(QPointF(0, 0), r, r);
    }

    p.restore();
}

} // namespace Draw
