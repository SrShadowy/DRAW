#include "canvas_snapshot_view.hpp"
#include "canvas_input_filter.hpp"
#include "../theme/theme.hpp"
#include "../common/ui_text.hpp"
#include <QMouseEvent>
#include <QPainter>
#include <QTabletEvent>

namespace Draw {

CanvasSnapshotView::CanvasSnapshotView(QWidget* parent) : QWidget(parent) {
    setObjectName("CanvasSnapshotView");
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setToolTip(UiText::tr("Clique para voltar a editar este documento"));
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
    if (ShouldIgnoreMouse(*event, tablet_seen_)) {   // F45: palma, dedo ou cópia da caneta
        return;
    }
    emit clicked();
}

void CanvasSnapshotView::tabletEvent(QTabletEvent* event) {
    tablet_seen_ = true;
    if (event->type() == QEvent::TabletPress) {
        event->accept();
        emit clicked();
        return;
    }
    event->ignore();
}

} // namespace Draw
