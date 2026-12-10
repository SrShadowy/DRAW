#include "canvas_snapshot_view.hpp"
#include "../theme/theme.hpp"
#include <QMouseEvent>
#include <QPainter>
#include <QTabletEvent>

namespace Draw {

CanvasSnapshotView::CanvasSnapshotView(QWidget* parent) : QWidget(parent) {
    setObjectName("CanvasSnapshotView");
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setToolTip("Clique para voltar a editar este documento");
}

void CanvasSnapshotView::SetSnapshot(const QPixmap& snapshot) {
    snapshot_ = snapshot;
    update();
}

void CanvasSnapshotView::ClearSnapshot() {
    snapshot_ = QPixmap();
    update();
}

void CanvasSnapshotView::SetHint(const QString& hint) {
    hint_ = hint;
    update();
}

void CanvasSnapshotView::paintEvent(QPaintEvent* /*event*/) {
    const auto& colors = Theme::Active().colors;
    QPainter painter(this);
    painter.fillRect(rect(), ThemeColors::ToQColor(colors.surface.deep));
    if (!snapshot_.isNull()) {
        // O retrato e o ultimo quadro do CanvasWidget nesta janela, ancorado como ele estava.
        painter.drawPixmap(0, 0, snapshot_);
    }
    if (!hint_.isEmpty()) {
        painter.setPen(ThemeColors::ToQColor(colors.text.muted));
        const QRect hint_rect = rect().adjusted(kHintMarginPx, kHintMarginPx, -kHintMarginPx, -kHintMarginPx);
        painter.drawText(hint_rect, Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWordWrap, hint_);
    }
}

void CanvasSnapshotView::mousePressEvent(QMouseEvent* event) {
    event->accept();
    emit clicked();
}

void CanvasSnapshotView::tabletEvent(QTabletEvent* event) {
    if (event->type() == QEvent::TabletPress) {
        event->accept();
        emit clicked();
        return;
    }
    event->ignore();
}

} // namespace Draw
