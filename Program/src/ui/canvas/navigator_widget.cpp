#include "navigator_widget.hpp"
#include "../../render/blend_modes.hpp"
#include "../common/ui_text.hpp"
#include <QPainter>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSlider>
#include <QPushButton>
#include <QLabel>
#include <cmath>
#include <algorithm>

namespace Draw {

NavigatorWidget::NavigatorWidget(QWidget* parent)
    : QWidget(parent) {
    setMinimumSize(140, 120);

    auto* main_layout = new QVBoxLayout(this);
    main_layout->setContentsMargins(4, 4, 4, 4);
    main_layout->setSpacing(4);
    main_layout->addStretch();

    // Controles de Zoom e Rotação
    auto* ctrl_layout = new QHBoxLayout();
    ctrl_layout->setSpacing(4);

    const QString compact_btn_style = QStringLiteral("QPushButton { padding: 1px 4px; }");

    auto* btn_zoom_out = new QPushButton("-", this);
    btn_zoom_out->setFixedSize(26, 22);
    btn_zoom_out->setStyleSheet(compact_btn_style);
    connect(btn_zoom_out, &QPushButton::clicked, this, [this]() {
        emit zoomChanged(std::max(0.125f, zoom_ * 0.8f));
    });

    auto* btn_zoom_reset = new QPushButton("100%", this);
    btn_zoom_reset->setFixedHeight(22);
    btn_zoom_reset->setMinimumWidth(46);
    btn_zoom_reset->setStyleSheet(compact_btn_style);
    connect(btn_zoom_reset, &QPushButton::clicked, this, [this]() {
        emit zoomChanged(1.0f);
    });

    auto* btn_zoom_in = new QPushButton("+", this);
    btn_zoom_in->setFixedSize(26, 22);
    btn_zoom_in->setStyleSheet(compact_btn_style);
    connect(btn_zoom_in, &QPushButton::clicked, this, [this]() {
        emit zoomChanged(std::min(32.0f, zoom_ * 1.25f));
    });

    auto* btn_rot_reset = new QPushButton("0°", this);
    btn_rot_reset->setFixedSize(34, 22);
    btn_rot_reset->setStyleSheet(compact_btn_style);
    connect(btn_rot_reset, &QPushButton::clicked, this, [this]() {
        emit rotationChanged(0.0f);
    });

    auto* btn_flip = new QPushButton("<>", this);
    btn_flip->setToolTip(UiText::tr("Flip View (Espelho)"));
    btn_flip->setFixedSize(30, 22);
    btn_flip->setStyleSheet(compact_btn_style);
    connect(btn_flip, &QPushButton::clicked, this, &NavigatorWidget::flipToggled);

    ctrl_layout->addWidget(btn_zoom_out);
    ctrl_layout->addWidget(btn_zoom_reset);
    ctrl_layout->addWidget(btn_zoom_in);
    ctrl_layout->addWidget(btn_rot_reset);
    ctrl_layout->addWidget(btn_flip);

    main_layout->addLayout(ctrl_layout);
}

void NavigatorWidget::SetCanvas(std::shared_ptr<Canvas> canvas) {
    canvas_ = canvas;
    RefreshThumbnail();
}

void NavigatorWidget::UpdateViewport(float zoom, float rotation, const QPointF& center, const QSizeF& view_size, bool flipped) {
    zoom_ = zoom;
    rotation_ = rotation;
    canvas_center_ = center;
    view_size_ = view_size;
    flipped_ = flipped;
    update();
}

void NavigatorWidget::UpdateThumbnail(const QImage& img) {
    if (img.isNull()) {
        return;
    }
    int cw = img.width();
    int ch = img.height();
    constexpr int THUMB_MAX = 192;
    int tw = cw > ch ? THUMB_MAX : std::max(1, (THUMB_MAX * cw) / ch);
    int th = ch >= cw ? THUMB_MAX : std::max(1, (THUMB_MAX * ch) / cw);

    thumbnail_cache_ = QImage(tw, th, QImage::Format_ARGB32_Premultiplied);
    QColor paper = Qt::white;
    if (canvas_) {
        const auto& pc = canvas_->PaperColor();
        paper = (pc.a > 0) ? QColor(pc.r, pc.g, pc.b, pc.a) : QColor(240, 240, 240);
    }
    thumbnail_cache_.fill(paper);
    QPainter p(&thumbnail_cache_);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawImage(QRect(0, 0, tw, th), img);
    p.end();
    update();
}

void NavigatorWidget::RefreshThumbnail() {
    update();
}

QRectF NavigatorWidget::GetThumbnailRect() const noexcept {
    float avail_h = height() - 32.0f;
    float avail_w = width() - 8.0f;
    if (avail_w <= 10.0f || avail_h <= 10.0f || thumbnail_cache_.isNull()) {
        return QRectF(4, 4, std::max(10.0f, avail_w), std::max(10.0f, avail_h));
    }

    float img_aspect = static_cast<float>(thumbnail_cache_.width()) / thumbnail_cache_.height();
    float area_aspect = avail_w / avail_h;

    float w = avail_w;
    float h = avail_h;
    if (area_aspect > img_aspect) {
        w = avail_h * img_aspect;
    } else {
        h = avail_w / img_aspect;
    }

    float x = 4.0f + (avail_w - w) * 0.5f;
    float y = 4.0f + (avail_h - h) * 0.5f;
    return QRectF(x, y, w, h);
}

void NavigatorWidget::PanFromThumbnailPos(const QPointF& pos) {
    if (!canvas_) {
        return;
    }
    QRectF tb = GetThumbnailRect();
    if (tb.width() <= 0 || tb.height() <= 0) {
        return;
    }

    float u = std::clamp((pos.x() - tb.left()) / tb.width(), 0.0, 1.0);
    float v = std::clamp((pos.y() - tb.top()) / tb.height(), 0.0, 1.0);

    float cx = u * canvas_->Width();
    float cy = v * canvas_->Height();
    emit panChanged(cx, cy);
}

void NavigatorWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QRectF tb = GetThumbnailRect();

    // Moldura do thumbnail
    painter.fillRect(tb, Qt::white);
    if (!thumbnail_cache_.isNull()) {
        painter.drawImage(tb, thumbnail_cache_);
    }
    painter.setPen(QPen(QColor(60, 60, 60), 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(tb);

    if (!canvas_ || canvas_->Width() <= 0 || canvas_->Height() <= 0) {
        return;
    }

    // Retângulo de Viewport (região visível na tela central)
    float u_center = canvas_center_.x() / canvas_->Width();
    float v_center = canvas_center_.y() / canvas_->Height();

    float view_w_doc = (view_size_.width() / zoom_) / canvas_->Width();
    float view_h_doc = (view_size_.height() / zoom_) / canvas_->Height();

    float vx = tb.left() + (u_center - view_w_doc * 0.5f) * tb.width();
    float vy = tb.top() + (v_center - view_h_doc * 0.5f) * tb.height();
    float vw = view_w_doc * tb.width();
    float vh = view_h_doc * tb.height();

    painter.save();
    painter.setPen(QPen(QColor(220, 50, 50), 1.5));
    painter.setBrush(QColor(220, 50, 50, 20));
    painter.drawRect(QRectF(vx, vy, vw, vh));
    painter.restore();
}

void NavigatorWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        is_dragging_rect_ = true;
        PanFromThumbnailPos(event->position());
    }
}

void NavigatorWidget::mouseMoveEvent(QMouseEvent* event) {
    if (is_dragging_rect_) {
        PanFromThumbnailPos(event->position());
    }
}

void NavigatorWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        is_dragging_rect_ = false;
    }
}

} // namespace Draw
