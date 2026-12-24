#include "color_loupe.hpp"
#include "../theme/theme.hpp"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kLoupeWidthPx = 84;
constexpr int kSwatchHeightPx = 48;
constexpr int kTextHeightPx = 20;
constexpr int kPointerGapPx = 22;   // a ponta da caneta e o dedo não cobrem a lupa
constexpr double kHalfPixel = 0.5;

} // namespace

QString ColorHexText(Color32 color) {
    return QColor(color.r, color.g, color.b).name().toUpper();
}

ColorLoupe::ColorLoupe() {
    setObjectName(QStringLiteral("colorLoupe"));
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setFocusPolicy(Qt::NoFocus);
    setFixedSize(kLoupeWidthPx, kSwatchHeightPx + kTextHeightPx);
    hide();
}

void ColorLoupe::ShowFor(QWidget& source, const QPointF& at, Color32 before, Color32 now) {
    QWidget* window = source.window();
    if (parentWidget() != window) {
        setParent(window);   // o painel pode ter ido para uma janela flutuante
    }
    const QPoint tip = source.mapTo(window, at.toPoint());
    int y = tip.y() - kPointerGapPx - height();
    if (y < 0) {
        y = tip.y() + kPointerGapPx;
    }
    const int x = std::clamp(tip.x() - width() / 2, 0, std::max(0, window->width() - width()));
    move(x, y);
    before_ = before;
    now_ = now;
    if (!isVisible()) {
        raise();
        show();
    }
    update();
}

void ColorLoupe::paintEvent(QPaintEvent*) {
    const ThemeSpec& spec = Theme::Active();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF frame = QRectF(rect()).adjusted(kHalfPixel, kHalfPixel, -kHalfPixel, -kHalfPixel);
    QPainterPath shape;
    shape.addRoundedRect(frame, spec.metrics.shape.radius_md_px, spec.metrics.shape.radius_md_px);
    painter.setClipPath(shape);
    painter.fillRect(rect(), ThemeColors::ToQColor(spec.colors.surface.elevated));
    const int half = width() / 2;
    painter.fillRect(0, 0, half, kSwatchHeightPx, QColor(before_.r, before_.g, before_.b));
    painter.fillRect(half, 0, width() - half, kSwatchHeightPx, QColor(now_.r, now_.g, now_.b));
    painter.setPen(ThemeColors::ToQColor(spec.colors.text.primary));
    painter.drawText(QRect(0, kSwatchHeightPx, width(), kTextHeightPx), Qt::AlignCenter, ColorHexText(now_));
    painter.setClipping(false);
    painter.setPen(QPen(ThemeColors::ToQColor(spec.colors.border.standard), spec.metrics.shape.border_thin_px));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(shape);
}

} // namespace Draw
