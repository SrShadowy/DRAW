#include "export_preview.hpp"
#include "../theme/theme.hpp"
#include <QPainter>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kPreviewSidePx = 300;
constexpr int kMinPreviewSidePx = 280;
constexpr double kMarginPx = 8;
constexpr int kCheckerPx = 8;
constexpr QColor kCheckerLight{255, 255, 255};
constexpr QColor kCheckerDark{204, 204, 204};

} // namespace

ExportPreview::ExportPreview(const QImage& thumbnail, QSize size, const QColor& paper, QWidget* parent)
    : QWidget(parent), thumbnail_(thumbnail), size_(size.expandedTo({1, 1})), paper_(paper) {
    setMinimumSize(kMinPreviewSidePx, kMinPreviewSidePx);
}

QSize ExportPreview::sizeHint() const {
    return {kPreviewSidePx, kPreviewSidePx};
}

void ExportPreview::SetTransparent(bool transparent) {
    transparent_ = transparent;
    update();
}

void ExportPreview::paintEvent(QPaintEvent*) {
    const ThemeSpec& spec = Theme::Active();
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.fillRect(rect(), ThemeColors::ToQColor(spec.colors.surface.deep));

    const QRectF area = QRectF(rect()).adjusted(kMarginPx, kMarginPx, -kMarginPx, -kMarginPx);
    const QSizeF fitted = QSizeF(size_).scaled(area.size(), Qt::KeepAspectRatio);
    const QRect sheet = QRectF(area.center() - QPointF(fitted.width() / 2, fitted.height() / 2), fitted).toRect();
    if (transparent_) {
        painter.save();
        painter.setClipRect(sheet);
        for (int y = 0; y < sheet.height(); y += kCheckerPx) {
            for (int x = 0; x < sheet.width(); x += kCheckerPx) {
                const bool dark = ((x + y) / kCheckerPx) % 2 != 0;
                painter.fillRect(QRect(sheet.topLeft() + QPoint(x, y), QSize(kCheckerPx, kCheckerPx)),
                                 dark ? kCheckerDark : kCheckerLight);
            }
        }
        painter.restore();
    } else {
        painter.fillRect(sheet, paper_);
    }
    painter.drawImage(sheet, thumbnail_);
    painter.setPen(ThemeColors::ToQColor(spec.colors.text.muted));
    painter.drawRect(sheet);
}

} // namespace Draw
