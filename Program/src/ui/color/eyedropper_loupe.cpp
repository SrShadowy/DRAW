#include "eyedropper_loupe.hpp"
#include "color_loupe.hpp"
#include "../theme/theme.hpp"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <utility>

namespace Draw {

namespace {

constexpr int kPixelSidePx = 8;      // cada pixel do desenho, ampliado
constexpr int kRingPx = 13;          // faixa com a cor nova e a atual
constexpr int kEdgePx = 2;           // contorno neutro: aparece sobre fundo claro e escuro
constexpr int kLensPx = EyedropperLoupe::kGridPixels * kPixelSidePx;
constexpr int kCirclePx = kLensPx + 2 * (kRingPx + kEdgePx);
constexpr int kLabelGapPx = 4;
constexpr int kLabelWidthPx = 72;
constexpr int kLabelHeightPx = 20;
constexpr int kPointerGapPx = 22;    // a ponta da caneta e o dedo não cobrem a lupa
constexpr double kHalfPixel = 0.5;
constexpr int kHalfTurnSixteenths = 180 * 16;

const QColor kDarkEdge(30, 30, 30);
const QColor kLightEdge(235, 235, 235);

QColor Opaque(Color32 color) { return QColor(color.r, color.g, color.b); }

// Direção de tamanho 1 de `from` para `to`.
QPointF Direction(const QPointF& from, const QPointF& to) {
    const QPointF delta = to - from;
    const double length = std::hypot(delta.x(), delta.y());
    return length > 0 ? delta / length : QPointF();
}

} // namespace

EyedropperLoupe::EyedropperLoupe() {
    setObjectName(QStringLiteral("eyedropperLoupe"));
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setFocusPolicy(Qt::NoFocus);
    setFixedSize(kCirclePx, kCirclePx + kLabelGapPx + kLabelHeightPx);
    hide();
}

QImage EyedropperLoupe::ReadGrid(const QPointF& at, const QPointF& right_of_at, const QPointF& below_at,
                                 double step, const std::function<QColor(const QPointF&)>& color_at) {
    const QPointF right = Direction(at, right_of_at) * step;
    const QPointF down = Direction(at, below_at) * step;
    constexpr int kMiddle = kGridPixels / 2;
    QImage pixels(kGridPixels, kGridPixels, QImage::Format_ARGB32);
    pixels.fill(Qt::transparent);
    for (int y = 0; y < kGridPixels; ++y) {
        for (int x = 0; x < kGridPixels; ++x) {
            const QColor color = color_at(at + right * (x - kMiddle) + down * (y - kMiddle));
            if (color.isValid()) {
                pixels.setPixelColor(x, y, color);
            }
        }
    }
    return pixels;
}

void EyedropperLoupe::ShowFor(QWidget& source, const QPointF& at, Reading reading) {
    QWidget* window = source.window();
    if (parentWidget() != window) {
        setParent(window);   // o canvas pode ter ido para uma janela flutuante
    }
    const QPoint tip = source.mapTo(window, at.toPoint());
    int y = tip.y() - kPointerGapPx - height();
    if (y < 0) {
        y = tip.y() + kPointerGapPx;
    }
    move(std::clamp(tip.x() - width() / 2, 0, std::max(0, window->width() - width())), y);
    reading_ = std::move(reading);
    if (!isVisible()) {
        raise();
        show();
    }
    update();
}

void EyedropperLoupe::PaintPixels(QPainter& painter, const QRectF& lens) const {
    QPainterPath circle;
    circle.addEllipse(lens);
    painter.save();
    painter.setClipPath(circle);
    painter.fillRect(lens, ThemeColors::ToQColor(Theme::Active().colors.surface.elevated));
    painter.drawImage(lens, reading_.pixels);   // sem suavizar: cada pixel aparece como é
    painter.restore();

    const QRectF middle(lens.center().x() - kPixelSidePx * kHalfPixel, lens.center().y() - kPixelSidePx * kHalfPixel,
                        kPixelSidePx, kPixelSidePx);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(kDarkEdge);
    painter.drawRect(middle.adjusted(-2, -2, 1, 1));
    painter.setPen(kLightEdge);
    painter.drawRect(middle.adjusted(-1, -1, 0, 0));
    painter.setRenderHint(QPainter::Antialiasing, true);
}

void EyedropperLoupe::paintEvent(QPaintEvent*) {
    const ThemeSpec& spec = Theme::Active();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF circle(0, 0, kCirclePx, kCirclePx);
    painter.setPen(Qt::NoPen);
    painter.setBrush(kDarkEdge);
    painter.drawEllipse(circle);
    painter.setBrush(kLightEdge);
    painter.drawEllipse(circle.adjusted(1, 1, -1, -1));

    const QRectF ring = circle.adjusted(kEdgePx, kEdgePx, -kEdgePx, -kEdgePx);
    painter.setBrush(Opaque(reading_.now));
    painter.drawPie(ring, 0, kHalfTurnSixteenths);
    painter.setBrush(Opaque(reading_.current));
    painter.drawPie(ring, kHalfTurnSixteenths, kHalfTurnSixteenths);

    const QRectF lens = ring.adjusted(kRingPx, kRingPx, -kRingPx, -kRingPx);
    PaintPixels(painter, lens);
    painter.setPen(QPen(kDarkEdge, 1));
    painter.drawEllipse(lens);

    const QRectF label((kCirclePx - kLabelWidthPx) / 2 + kHalfPixel, kCirclePx + kLabelGapPx + kHalfPixel,
                       kLabelWidthPx - 1, kLabelHeightPx - 1);
    painter.setBrush(ThemeColors::ToQColor(spec.colors.surface.elevated));
    painter.setPen(QPen(ThemeColors::ToQColor(spec.colors.border.standard), spec.metrics.shape.border_thin_px));
    painter.drawRoundedRect(label, spec.metrics.shape.radius_md_px, spec.metrics.shape.radius_md_px);
    painter.setPen(ThemeColors::ToQColor(spec.colors.text.primary));
    painter.drawText(label, Qt::AlignCenter, ColorHexText(reading_.now));
}

} // namespace Draw
