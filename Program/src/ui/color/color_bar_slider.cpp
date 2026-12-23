#include "color_bar_slider.hpp"
#include "../theme/theme.hpp"

#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr int kBarHeightPx = 10;
constexpr int kBarTopPx = 2;
constexpr double kBarRadiusPx = 2;
// Marcador: ponta para cima, entrando um pouco na barra, e corpo reto embaixo.
constexpr double kMarkerHalfWidthPx = 6;
constexpr double kMarkerTopPx = 8;
constexpr double kMarkerShoulderPx = 14;
constexpr double kMarkerBottomPx = 20;
constexpr int kWidgetHeightPx = 22;
constexpr int kPreferredWidthPx = 120;
constexpr int kMinimumWidthPx = 40;
constexpr double kOutlinePx = 1;
constexpr double kFocusOutlinePx = 2;
// Claro com contorno escuro: aparece sobre qualquer cor da barra e nos temas claro e escuro.
const QColor kMarkerFill(240, 240, 240);
const QColor kMarkerOutline(30, 30, 30);

} // namespace

ColorBarSlider::ColorBarSlider(QWidget* parent) : QSlider(Qt::Horizontal, parent) {
    setFixedHeight(kWidgetHeightPx);
}

void ColorBarSlider::SetStops(const QGradientStops& stops) {
    if (stops == stops_) {
        return;
    }
    stops_ = stops;
    update();
}

QRectF ColorBarSlider::BarRect() const noexcept {
    // Sobra meio marcador de cada lado: nos extremos ele fica inteiro dentro do widget.
    const double side = kMarkerHalfWidthPx + kOutlinePx;
    return QRectF(side, kBarTopPx, std::max(double{1}, width() - 2 * side), kBarHeightPx);
}

double ColorBarSlider::XForValue(int value) const noexcept {
    const QRectF bar = BarRect();
    const int range = std::max(1, maximum() - minimum());
    return bar.left() + bar.width() * (value - minimum()) / range;
}

int ColorBarSlider::ValueAt(double x) const noexcept {
    const QRectF bar = BarRect();
    const double along = std::clamp((x - bar.left()) / bar.width(), double{0}, double{1});
    return minimum() + static_cast<int>(std::lround(along * (maximum() - minimum())));
}

QSize ColorBarSlider::sizeHint() const { return QSize(kPreferredWidthPx, kWidgetHeightPx); }
QSize ColorBarSlider::minimumSizeHint() const { return QSize(kMinimumWidthPx, kWidgetHeightPx); }

void ColorBarSlider::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const auto& colors = Theme::Active().colors;

    const QRectF bar = BarRect();
    QLinearGradient gradient(bar.topLeft(), bar.topRight());
    gradient.setStops(stops_);
    painter.setPen(QPen(ThemeColors::ToQColor(colors.border.standard), kOutlinePx));
    painter.setBrush(gradient);
    painter.drawRoundedRect(bar, kBarRadiusPx, kBarRadiusPx);

    const double x = XForValue(sliderPosition());
    QPainterPath marker(QPointF(x, kMarkerTopPx));
    marker.lineTo(x + kMarkerHalfWidthPx, kMarkerShoulderPx);
    marker.lineTo(x + kMarkerHalfWidthPx, kMarkerBottomPx);
    marker.lineTo(x - kMarkerHalfWidthPx, kMarkerBottomPx);
    marker.lineTo(x - kMarkerHalfWidthPx, kMarkerShoulderPx);
    marker.closeSubpath();
    const bool focused = hasFocus();
    painter.setPen(QPen(focused ? palette().color(QPalette::Highlight) : kMarkerOutline,
                        focused ? kFocusOutlinePx : kOutlinePx, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(kMarkerFill);
    painter.drawPath(marker);
}

void ColorBarSlider::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    setSliderDown(true);
    setSliderPosition(ValueAt(event->position().x()));
    event->accept();
}

void ColorBarSlider::mouseMoveEvent(QMouseEvent* event) {
    if (!isSliderDown()) {
        event->ignore();
        return;
    }
    setSliderPosition(ValueAt(event->position().x()));
    event->accept();
}

void ColorBarSlider::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || !isSliderDown()) {
        event->ignore();
        return;
    }
    setSliderDown(false);
    event->accept();
}

} // namespace Draw
