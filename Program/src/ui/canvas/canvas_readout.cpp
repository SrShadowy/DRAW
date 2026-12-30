#include "canvas_readout.hpp"
#include <QFontMetrics>
#include <QPainter>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kPaddingX = 8;
constexpr int kPaddingY = 4;
constexpr int kCornerRadius = 4;
constexpr int kEdgeMarginPx = 4;   // distância mínima da borda do canvas
constexpr int kBackgroundGray = 20;
constexpr int kBackgroundAlpha = 200;

} // namespace

void DrawReadoutLabel(QPainter& painter, QPoint top_center, QSize view_size, const QString& text) {
    const QSize text_size = QFontMetrics(painter.font()).size(Qt::TextSingleLine, text);
    QRect box(0, 0, text_size.width() + 2 * kPaddingX, text_size.height() + 2 * kPaddingY);
    const int max_left = std::max(kEdgeMarginPx, view_size.width() - box.width() - kEdgeMarginPx);
    const int max_top = std::max(kEdgeMarginPx, view_size.height() - box.height() - kEdgeMarginPx);
    box.moveLeft(std::clamp(top_center.x() - box.width() / 2, kEdgeMarginPx, max_left));
    box.moveTop(std::clamp(top_center.y(), kEdgeMarginPx, max_top));

    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(kBackgroundGray, kBackgroundGray, kBackgroundGray, kBackgroundAlpha));
    painter.drawRoundedRect(box, kCornerRadius, kCornerRadius);
    painter.setPen(Qt::white);
    painter.drawText(box, Qt::AlignCenter, text);
    painter.restore();
}

} // namespace Draw
