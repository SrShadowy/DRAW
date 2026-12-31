#include "floating_picture.hpp"

#include <QPainter>
#include <QStyle>
#include <cmath>
#include <numbers>

namespace Draw {

namespace {

constexpr int kSwayMs = 4200;
constexpr int kResizeMs = 280;
constexpr double kRisePx = 5.0;
constexpr double kTiltDegrees = 2.5;
constexpr int kRoomPx = 10;   // folga em volta: a figura sobe e inclina sem cortar

bool MovementAllowed(const QWidget& widget) {
    return widget.style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, &widget) > 0;
}

} // namespace

FloatingPicture::FloatingPicture(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    sway_.setDuration(kSwayMs);
    sway_.setStartValue(0.0);
    sway_.setEndValue(1.0);
    sway_.setLoopCount(-1);
    connect(&sway_, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    resize_.setDuration(kResizeMs);
    resize_.setEasingCurve(QEasingCurve::InOutCubic);
    connect(&resize_, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) { SetHeight(value.toInt()); });
}

void FloatingPicture::Show(const QString& path, int height_px) {
    const bool same = path == path_;
    if (!same) {
        path_ = path;
        original_ = QPixmap(path);
        scaled_ = QPixmap();
    }
    resize_.stop();
    if (!same || !isVisible() || !MovementAllowed(*this)) {
        SetHeight(height_px);
        update();
        return;
    }
    resize_.setStartValue(height_px_);
    resize_.setEndValue(height_px);
    resize_.start();
}

void FloatingPicture::SetHeight(int height_px) {
    height_px_ = height_px;
    setFixedHeight(height_px + 2 * kRoomPx);
}

void FloatingPicture::paintEvent(QPaintEvent*) {
    const double dpr = devicePixelRatioF();
    const int physical = qRound(height_px_ * dpr);
    if (original_.isNull() || physical <= 0) {
        return;
    }
    if (scaled_.height() != physical) {
        scaled_ = original_.scaledToHeight(physical, Qt::SmoothTransformation);
        scaled_.setDevicePixelRatio(dpr);
    }
    const double turn = std::sin(sway_.currentValue().toDouble() * 2 * std::numbers::pi);
    const QSizeF size = scaled_.deviceIndependentSize();
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QPointF middle = QRectF(rect()).center();
    painter.translate(middle.x(), middle.y() - turn * kRisePx);
    painter.rotate(turn * kTiltDegrees);
    painter.drawPixmap(QPointF(-size.width() / 2, -size.height() / 2), scaled_);
}

void FloatingPicture::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (MovementAllowed(*this)) {
        sway_.start();
    }
}

void FloatingPicture::hideEvent(QHideEvent* event) {
    QWidget::hideEvent(event);
    sway_.stop();
}

} // namespace Draw
