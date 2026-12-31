#include "drag_strip.hpp"

#include "../theme/theme.hpp"
#include <QMouseEvent>
#include <QPainter>

namespace Draw::Zones {

namespace {
constexpr int kLinePx = 2;
}

DragStrip::DragStrip(Qt::Orientation moves, QWidget* parent) : QWidget(parent), moves_(moves) {
    setObjectName(QStringLiteral("dragStrip"));
    setCursor(moves == Qt::Horizontal ? Qt::SplitHCursor : Qt::SplitVCursor);
    setStyleSheet(QStringLiteral("background: transparent;"));   // o tema pinta todo QWidget
    setAttribute(Qt::WA_Hover);   // a linha acende quando o ponteiro chega
}

void DragStrip::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    // Na tela, e não aqui dentro: a tira anda junto com o que ela muda.
    start_ = event->globalPosition().toPoint();
    active_ = true;
    update();
    emit started();
}

void DragStrip::mouseMoveEvent(QMouseEvent* event) {
    if (active_) {
        const QPoint moved = event->globalPosition().toPoint() - start_;
        emit dragged(moves_ == Qt::Horizontal ? moved.x() : moved.y());
    }
}

void DragStrip::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && active_) {
        active_ = false;
        update();
        emit finished();
    }
}

void DragStrip::paintEvent(QPaintEvent*) {
    if (!active_ && !underMouse()) {
        return;
    }
    QPainter painter(this);
    const QRect line = moves_ == Qt::Horizontal ? QRect((width() - kLinePx) / 2, 0, kLinePx, height())
                                                : QRect(0, (height() - kLinePx) / 2, width(), kLinePx);
    painter.fillRect(line, QColor(Theme::Active().colors.brand.primary_action));
}

} // namespace Draw::Zones
