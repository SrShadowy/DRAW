#include "desk_pointer.hpp"

#include "../canvas/canvas_input_filter.hpp"
#include <QApplication>
#include <QLineF>
#include <QMouseEvent>
#include <QTabletEvent>

namespace Draw {

namespace {

constexpr double kPenDoubleReachPx = 12;

} // namespace

DeskPointer::DeskPointer(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setStyleSheet(QStringLiteral("background: transparent; border: none;"));   // o fundo do tema pintaria a caixa toda
}

void DeskPointer::mousePressEvent(QMouseEvent* event) {
    if (ShouldIgnoreMouse(*event, tablet_seen_)) {
        return;   // cópia da caneta
    }
    if (event->button() == Qt::RightButton) {
        return;   // o menu é daqui; seguindo adiante, o do canvas abriria junto
    }
    pressed_ = event->button() == Qt::LeftButton && Press(event->globalPosition(), event->modifiers());
    event->setAccepted(pressed_);
}

void DeskPointer::mouseMoveEvent(QMouseEvent* event) {
    if (pressed_) {
        Move(event->globalPosition(), event->modifiers());
    } else if (event->buttons() == Qt::NoButton) {
        Hover(event->globalPosition());
    } else {
        event->ignore();
    }
}

void DeskPointer::mouseReleaseEvent(QMouseEvent* event) {
    if (!pressed_ || event->button() != Qt::LeftButton) {
        event->setAccepted(event->button() == Qt::RightButton);
        return;
    }
    pressed_ = false;
    Release(event->globalPosition());
}

void DeskPointer::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    if (!ShouldIgnoreMouse(*event, tablet_seen_)) {
        DoubleClick(event->globalPosition());
    }
}

void DeskPointer::tabletEvent(QTabletEvent* event) {
    tablet_seen_ = true;
    const QPointF at = event->globalPosition();
    if (event->type() == QEvent::TabletPress) {
        if (event->button() != Qt::LeftButton) {
            event->ignore();
            return;
        }
        const bool twice = pen_down_.isValid() && pen_down_.elapsed() < QApplication::doubleClickInterval() &&
                           QLineF(pen_at_, at).length() < kPenDoubleReachPx;
        pen_down_.start();
        pen_at_ = at;
        if (twice) {
            pen_down_.invalidate();
            DoubleClick(at);
            event->accept();
            return;
        }
        pressed_ = Press(at, event->modifiers());
        event->setAccepted(pressed_);
        return;
    }
    if (event->type() == QEvent::TabletRelease && pressed_) {
        pressed_ = false;
        Release(at);
    } else if (pressed_) {
        Move(at, event->modifiers());
    } else if (event->buttons() == Qt::NoButton) {
        Hover(at);
    } else {
        event->ignore();
        return;
    }
    event->accept();
}

} // namespace Draw
