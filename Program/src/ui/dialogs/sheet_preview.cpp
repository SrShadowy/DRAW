#include "sheet_preview.hpp"
#include "../theme/theme.hpp"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kPreviewWidthPx = 210;
constexpr int kPreviewHeightPx = 170;
constexpr double kMarginPx = 14;
constexpr double kCornerPx = 8;
constexpr double kMinSheetSidePx = 2;   // folha muito comprida ainda aparece
constexpr int kCheckerPx = 6;
const QColor kCheckerLight(255, 255, 255);
const QColor kCheckerDark(214, 214, 218);

void PaintPaper(QPainter& painter, const QRectF& place, const QColor& paper) {
    if (paper.alpha() == 255) {
        painter.fillRect(place, paper);
        return;
    }
    painter.save();
    painter.setClipRect(place, Qt::IntersectClip);
    painter.fillRect(place, kCheckerLight);
    const QPointF origin = place.topLeft();
    for (int row = 0; row * kCheckerPx < place.height(); ++row) {
        for (int column = row % 2; column * kCheckerPx < place.width(); column += 2) {
            painter.fillRect(QRectF(origin + QPointF(column, row) * kCheckerPx, QSizeF(kCheckerPx, kCheckerPx)),
                             kCheckerDark);
        }
    }
    painter.restore();
}

} // namespace

SheetPreview::SheetPreview(QWidget* parent) : QWidget(parent) {
    setMinimumSize(kPreviewWidthPx, kPreviewHeightPx);
}

QSize SheetPreview::sizeHint() const {
    return {kPreviewWidthPx, kPreviewHeightPx};
}

void SheetPreview::SetSheet(const Sheet& sheet) {
    sheet_ = sheet;
    update();
}

QRectF SheetPreview::SheetRect() const {
    const QRectF area = QRectF(rect()).adjusted(kMarginPx, kMarginPx, -kMarginPx, -kMarginPx);
    const QSizeF fitted = QSizeF(sheet_.size).scaled(area.size(), Qt::KeepAspectRatio)
                              .expandedTo(QSizeF(kMinSheetSidePx, kMinSheetSidePx));
    return {area.center() - QPointF(fitted.width() / 2, fitted.height() / 2), fitted};
}

void SheetPreview::PaintMargins(QPainter& painter, const QRectF& place) const {
    const MarginLines lines = MarginLinesOf(sheet_.margins, sheet_.size.width(), sheet_.size.height(), sheet_.dpi);
    const double scale = place.width() / sheet_.size.width();
    painter.setPen(QPen(ThemeColors::ToQColor(Theme::Active().colors.brand.primary_action), 1, Qt::DashLine));
    for (const std::optional<SheetBox>& box : {lines.cut, lines.safe}) {
        if (box) {
            painter.drawRect(QRectF(place.topLeft() + QPointF(box->x0, box->y0) * scale,
                                    QSizeF(box->x1 - box->x0, box->y1 - box->y0) * scale));
        }
    }
}

void SheetPreview::paintEvent(QPaintEvent*) {
    const ThemePalette& colors = Theme::Active().colors;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(ThemeColors::ToQColor(colors.surface.control));
    painter.drawRoundedRect(rect(), kCornerPx, kCornerPx);
    painter.setBrush(Qt::NoBrush);
    const QRectF place = SheetRect();
    PaintPaper(painter, place, sheet_.paper);
    painter.setPen(ThemeColors::ToQColor(colors.border.hover));
    painter.drawRect(place);
    PaintMargins(painter, place);
}

} // namespace Draw
