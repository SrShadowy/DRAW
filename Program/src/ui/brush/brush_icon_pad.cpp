#include "brush_icon_pad.hpp"
#include "../theme/theme.hpp"
#include <QMouseEvent>
#include <QPainter>
#include <algorithm>

namespace Draw {

namespace {

constexpr size_t kMaxUndoSteps = 30;

QImage BlankSheet() {
    QImage sheet(kBrushIconSidePx, kBrushIconSidePx, QImage::Format_ARGB32_Premultiplied);
    sheet.fill(Qt::transparent);
    return sheet;
}

} // namespace

BrushIconPad::BrushIconPad(QWidget* parent)
    : QWidget(parent), sheet_(BlankSheet()), ink_(Theme::Active().colors.text.primary) {
    setMinimumSize(2 * kBrushIconSidePx, 2 * kBrushIconSidePx);
    setCursor(Qt::CrossCursor);
}

void BrushIconPad::SetImage(const QImage& image) {
    sheet_ = BlankSheet();
    before_.clear();
    if (!image.isNull()) {
        const QImage fitted = image.scaled(sheet_.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QPainter painter(&sheet_);
        painter.drawImage((sheet_.width() - fitted.width()) / 2, (sheet_.height() - fitted.height()) / 2, fitted);
    }
    update();
    emit imageChanged();
}

bool BrushIconPad::IsBlank() const {
    for (int y = 0; y < sheet_.height(); ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(sheet_.constScanLine(y));
        if (std::any_of(row, row + sheet_.width(), [](QRgb pixel) { return qAlpha(pixel) != 0; })) {
            return false;
        }
    }
    return true;
}

void BrushIconPad::RememberForUndo() {
    if (before_.size() == kMaxUndoSteps) {
        before_.erase(before_.begin());
    }
    before_.push_back(sheet_);
}

void BrushIconPad::Undo() {
    if (before_.empty() || drawing_) {
        return;
    }
    sheet_ = before_.back();
    before_.pop_back();
    update();
    emit imageChanged();
}

void BrushIconPad::Clear() {
    if (IsBlank() || drawing_) {
        return;
    }
    RememberForUndo();
    sheet_ = BlankSheet();
    update();
    emit imageChanged();
}

QRectF BrushIconPad::SheetRect() const {
    const int side = std::min(width(), height());
    return QRectF((width() - side) / 2, (height() - side) / 2, side, side);
}

QPointF BrushIconPad::ToSheet(QPointF widget_pos) const {
    const QRectF area = SheetRect();
    return (widget_pos - area.topLeft()) * (kBrushIconSidePx / area.width());
}

void BrushIconPad::StrokeTo(QPointF sheet_pos) {
    QPainter painter(&sheet_);
    painter.setRenderHint(QPainter::Antialiasing);
    if (erasing_) {
        painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    }
    painter.setPen(QPen(erasing_ ? QColor(Qt::black) : ink_, pen_width_, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (sheet_pos == last_) {
        painter.drawPoint(sheet_pos);
    } else {
        painter.drawLine(last_, sheet_pos);
    }
    last_ = sheet_pos;
    update();
}

void BrushIconPad::paintEvent(QPaintEvent*) {
    const auto& colors = Theme::Active().colors;
    const QRectF area = SheetRect();
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.fillRect(area, QColor(colors.surface.panel));   // o fundo em que o ícone vai aparecer
    painter.drawImage(area, sheet_);
    painter.setPen(QColor(colors.border.control));
    painter.drawRect(area.adjusted(0, 0, -1, -1));
}

void BrushIconPad::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    RememberForUndo();
    drawing_ = true;
    last_ = ToSheet(event->position());
    StrokeTo(last_);
}

void BrushIconPad::mouseMoveEvent(QMouseEvent* event) {
    if (drawing_) {
        StrokeTo(ToSheet(event->position()));
    }
}

void BrushIconPad::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && drawing_) {
        drawing_ = false;
        emit imageChanged();
    }
}

} // namespace Draw
