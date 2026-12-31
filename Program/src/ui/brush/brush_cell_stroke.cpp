// A célula da paleta nas interfaces por zonas: o nome em cima e o traço do pincel embaixo.

#include "../theme/theme.hpp"
#include "brush_cell_widget.hpp"
#include <QPainter>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kCellHeightPx = 58;
constexpr int kPaddingPx = 8;
constexpr int kNameTopPx = 5;
constexpr int kNameHeightPx = 18;
constexpr int kStrokeHeightPx = 30;
constexpr int kStrokeBottomPx = 3;
constexpr int kIconPx = 20;

} // namespace

void BrushCellWidget::UseStrokeLook() {
    stroke_look_ = true;
    setFixedHeight(kCellHeightPx);
    AskStroke();
}

QSize BrushCellWidget::StrokeSize() const {
    return {std::max(1, width() - 2 * kPaddingPx), kStrokeHeightPx};
}

void BrushCellWidget::SetStroke(const QPixmap& stroke) {
    stroke_ = stroke;
    stroke_state_ = Stroke::Ready;
    update();
}

void BrushCellWidget::AskStroke() {
    stroke_state_ = Stroke::Waiting;
    update();
}

void BrushCellWidget::DropStroke() {
    stroke_ = QPixmap();
    AskStroke();
}

void BrushCellWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    AskStroke();   // o traço ocupa a largura da célula
}

void BrushCellWidget::PaintStrokeLook() {
    if (WantsStroke()) {
        emit strokeNeeded();
    }
    const ThemeSpec& spec = Theme::Active();
    const auto& c = spec.colors;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (is_selected_ || underMouse()) {
        const double radius = spec.metrics.shape.radius_lg_px;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(is_selected_ ? c.brand.primary_soft_bg : c.surface.control));
        p.drawRoundedRect(rect(), radius, radius);
    }
    const int text_width = width() - 2 * kPaddingPx;
    p.setPen(QColor(is_selected_ ? c.brand.primary_soft_text : c.text.primary));
    p.drawText(QRect(kPaddingPx, kNameTopPx, text_width, kNameHeightPx), Qt::AlignLeft | Qt::AlignVCenter,
               fontMetrics().elidedText(content_.display_name, Qt::ElideRight, text_width));
    const QRect place(QPoint(kPaddingPx, height() - kStrokeHeightPx - kStrokeBottomPx), StrokeSize());
    if (!stroke_.isNull()) {
        p.drawPixmap(place.topLeft(), stroke_);
    } else if (stroke_state_ == Stroke::Ready) {
        const QRect icon(place.left(), place.center().y() - kIconPx / 2, kIconPx, kIconPx);
        content_.icon.paint(&p, icon);
    }
}

} // namespace Draw
