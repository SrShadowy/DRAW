#include "reference_card.hpp"
#include "reference_desk.hpp"

#include "../theme/theme.hpp"
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QWheelEvent>

namespace Draw {

namespace {

constexpr double kTurnGapPx = 26;
constexpr int kGripRoomPx = 14;     // em volta de cada puxador
constexpr int kEdgeRoomPx = 2;
constexpr double kPinnedEdgePx = 3;
constexpr double kDotLinePx = 2;

QPolygonF CornersOf(const ReferenceGrips& grips) {
    return QPolygonF(QList<QPointF>(grips.corners.begin(), grips.corners.end()));
}

QRect Around(const QPointF& point, int room) {
    return QRect(point.toPoint() - QPoint(room, room), QSize(2 * room, 2 * room));
}

} // namespace

void PaintTwinDot(QPainter& painter, const QPointF& at, const QColor& color) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(color);
    painter.setPen(QPen(QColor(0, 0, 0, 150), 2 * kDotLinePx));
    painter.drawEllipse(at, kTwinDotPx - kDotLinePx, kTwinDotPx - kDotLinePx);
    painter.setPen(QPen(Qt::white, kDotLinePx));
    painter.drawEllipse(at, kTwinDotPx - kDotLinePx, kTwinDotPx - kDotLinePx);
    painter.restore();
}

ReferenceCard::ReferenceCard(QWidget* canvas, ReferenceDesk& desk, size_t index)
    : DeskPointer(canvas), desk_(desk), index_(index) {
    setObjectName(QStringLiteral("referenceCard"));
    setProperty(kReferenceKeysProperty, true);
    setFocusPolicy(Qt::NoFocus);   // a mesa dá o teclado a quem for clicado
}

ReferenceGrips ReferenceCard::Grips() const {
    ReferenceGrips grips;
    for (size_t i = 0; i < grips.corners.size(); ++i) {
        grips.corners[i] = ReferenceCorner(item_, i);
    }
    grips.turn = (grips.corners[2] + grips.corners[3]) / 2 +
                 RotateReferencePoint(item_.rotation_deg, QPointF(0, kTurnGapPx));
    return grips;
}

void ReferenceCard::Put(const ReferenceItem& item, bool selected) {
    item_ = item;
    selected_ = selected;
    const ReferenceGrips grips = Grips();
    const QPolygonF corners = CornersOf(grips);
    QRegion area(corners.toPolygon());
    area += area.translated(kEdgeRoomPx, kEdgeRoomPx) + area.translated(-kEdgeRoomPx, -kEdgeRoomPx);
    if (selected) {
        for (const QPointF& corner : grips.corners) {
            area += Around(corner, kGripRoomPx);
        }
        area += Around(grips.turn, kGripRoomPx);
    }
    // Aproximada demais, só a parte à vista vira janela.
    area &= parentWidget()->rect().adjusted(-kGripRoomPx, -kGripRoomPx, kGripRoomPx, kGripRoomPx);
    if (area.isEmpty()) {
        hide();
        return;
    }
    const QRect box = area.boundingRect();
    setGeometry(box);
    setMask(area.translated(-box.topLeft()));
    update();
    show();
}

void ReferenceCard::SetDot(const std::optional<QPointF>& uv) {
    if (dot_ != uv) {
        dot_ = uv;
        update();
    }
}

void ReferenceCard::SetCrop(const QRectF& uv) {
    crop_ = uv;
    update();
}

void ReferenceCard::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    painter.translate(-pos());
    PaintToned(painter, geometry(), tones_, [this](QPainter& into) { PaintReference(into, item_); });
    const ReferenceGrips grips = Grips();
    if (!crop_.isNull()) {
        PaintReferenceCrop(painter, item_, crop_);
    }
    if (selected_) {
        grips.Paint(painter);
    } else if (item_.pinned) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(Theme::Active().colors.surface.window), kPinnedEdgePx));
        painter.drawPolygon(CornersOf(grips));
    }
    if (dot_) {
        PaintTwinDot(painter, ReferencePointAt(item_, *dot_), ReferenceColorAt(item_, *dot_));
    }
}

bool ReferenceCard::Press(const QPointF& global, Qt::KeyboardModifiers modifiers) {
    return desk_.PressCard(index_, global, modifiers);
}

void ReferenceCard::Move(const QPointF& global, Qt::KeyboardModifiers modifiers) {
    desk_.MovePointer(global, modifiers);
}

void ReferenceCard::Release(const QPointF& global) {
    desk_.ReleasePointer(global);
}

void ReferenceCard::DoubleClick(const QPointF&) {
    desk_.LookAt(index_);
}

void ReferenceCard::Hover(const QPointF& global) {
    desk_.HoverCard(index_, global);
}

void ReferenceCard::leaveEvent(QEvent*) {
    desk_.LeaveCard();
}

// Fixada, a roda aproxima dentro da moldura; solta, ela é do desenho, como no resto do canvas.
void ReferenceCard::wheelEvent(QWheelEvent* event) {
    event->accept();
    if (desk_.WheelCard(index_, event->globalPosition(), event->angleDelta().y())) {
        return;
    }
    QWheelEvent forward(mapToParent(event->position()), event->globalPosition(), event->pixelDelta(), event->angleDelta(),
                        event->buttons(), event->modifiers(), event->phase(), event->inverted());
    QCoreApplication::sendEvent(parentWidget(), &forward);
}

void ReferenceCard::contextMenuEvent(QContextMenuEvent* event) {
    desk_.ShowMenu(index_, event->globalPos());
}

bool ReferenceCard::event(QEvent* event) {
    if (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress) {
        const auto& key = *static_cast<QKeyEvent*>(event);
        if (OwnsReferenceKey(key)) {
            event->accept();
            if (event->type() == QEvent::KeyPress) {
                desk_.PressKey(key);
            }
            return true;
        }
    }
    return QWidget::event(event);
}

} // namespace Draw
