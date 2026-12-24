#include "canvas_resize_preview.hpp"
#include "../theme/theme.hpp"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kPreviewWidthPx = 320;
constexpr int kPreviewHeightPx = 170;
constexpr double kMarginPx = 8;
constexpr int kLostTintAlpha = 130;
constexpr double kNewSheetPenPx = 2;

} // namespace

CanvasResizePreview::CanvasResizePreview(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(kPreviewHeightPx);
}

QSize CanvasResizePreview::sizeHint() const {
    return {kPreviewWidthPx, kPreviewHeightPx};
}

void CanvasResizePreview::SetDocument(const QImage& thumbnail, QSize size, const QColor& paper) {
    thumbnail_ = thumbnail;
    paper_ = paper;
    now_ = size;
    update();
}

void CanvasResizePreview::SetNewSize(QSize size, CanvasAnchor anchor) {
    new_ = size;
    anchor_ = anchor;
    update();
}

CanvasResizePreview::Sheets CanvasResizePreview::SheetRects() const {
    const auto shift = CanvasResizeShift(now_.width(), now_.height(), new_.width(), new_.height(), anchor_);
    // Na conta da folha de agora: a nova começa onde o desenho dela seria empurrado de volta.
    const QRectF now(QPointF(0, 0), QSizeF(now_));
    const QRectF resized(QPointF(-shift.first, -shift.second), QSizeF(new_));
    const QRectF all = now.united(resized);
    const QRectF area = QRectF(rect()).adjusted(kMarginPx, kMarginPx, -kMarginPx, -kMarginPx);
    const double scale = std::min(area.width() / all.width(), area.height() / all.height());
    const QPointF origin = area.center() - all.center() * scale;
    const auto place = [&](const QRectF& sheet) {
        return QRectF(origin + sheet.topLeft() * scale, sheet.size() * scale);
    };
    return {place(now), place(resized)};
}

bool CanvasResizePreview::LosesContent() const noexcept {
    return new_.width() < now_.width() || new_.height() < now_.height();
}

void CanvasResizePreview::paintEvent(QPaintEvent*) {
    const ThemeSpec& spec = Theme::Active();
    const Sheets sheets = SheetRects();
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.fillRect(rect(), ThemeColors::ToQColor(spec.colors.surface.deep));
    painter.fillRect(sheets.resized, paper_);
    painter.fillRect(sheets.now, paper_);
    painter.drawImage(sheets.now, thumbnail_);

    QPainterPath lost;
    lost.addRect(sheets.now);
    QPainterPath kept;
    kept.addRect(sheets.resized);
    QColor tint = ThemeColors::ToQColor(spec.colors.semantic.danger);
    tint.setAlpha(kLostTintAlpha);
    painter.fillPath(lost.subtracted(kept), tint);

    // A folha de agora também tem contorno: papel branco crescendo em papel branco não se via.
    painter.setPen(ThemeColors::ToQColor(spec.colors.text.muted));
    painter.drawRect(sheets.now);
    painter.setPen(QPen(ThemeColors::ToQColor(spec.colors.border.focus), kNewSheetPenPx));
    painter.drawRect(sheets.resized);
}

} // namespace Draw
