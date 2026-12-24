#include "gradient_bar.hpp"
#include "../theme/theme.hpp"
#include "../common/ui_text.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <utility>

namespace Draw {

namespace {

constexpr int kBarHeightPx = 20;
constexpr int kBarTopPx = 2;
constexpr int kCheckerPx = 5;
constexpr int kMarkerHalfWidthPx = 6;
constexpr int kMarkerTopPx = 18;
constexpr int kMarkerShoulderPx = 25;
constexpr int kMarkerBottomPx = 37;
constexpr int kWidgetHeightPx = 40;
constexpr int kPreferredWidthPx = 160;
constexpr double kOutlinePx = 1;
constexpr double kSelectedOutlinePx = 2;
const QColor kCheckerLight(205, 205, 205);
const QColor kCheckerDark(150, 150, 150);
const QColor kMarkerOutline(30, 30, 30);
const QColor kMarkerInnerLine(240, 240, 240);

QColor OverChecker(const GradientSample& sample) {
    QColor color(sample.color.r, sample.color.g, sample.color.b);
    color.setAlphaF(static_cast<float>(sample.color.a / 255.0 * sample.opacity));
    return color;
}

void PaintChecker(QPainter& painter, const QRect& rect) {
    painter.fillRect(rect, kCheckerLight);
    for (int y = 0; y < rect.height(); y += kCheckerPx) {
        for (int x = (y / kCheckerPx % 2) * kCheckerPx; x < rect.width(); x += 2 * kCheckerPx) {
            painter.fillRect(QRect(rect.x() + x, rect.y() + y, kCheckerPx, kCheckerPx).intersected(rect), kCheckerDark);
        }
    }
}

} // namespace

void PaintGradientRamp(QPainter& painter, const QRect& rect, const GradientRamp& ramp) {
    PaintChecker(painter, rect);
    const double last = std::max(1, rect.width() - 1);
    for (int x = 0; x < rect.width(); ++x) {
        painter.fillRect(rect.x() + x, rect.y(), 1, rect.height(), OverChecker(SampleGradient(ramp, x / last)));
    }
}

GradientBar::GradientBar(QWidget* parent) : QWidget(parent), gradient_(FactoryGradients().front()) {
    setFixedHeight(kWidgetHeightPx);
    setToolTip(UiText::tr("Clique na barra para pôr outra cor. Arraste um marcador para mudar a posição\n"
               "e dê dois cliques nele para escolher a cor."));
}

void GradientBar::SetGradient(const GradientPreset& gradient, int selected) {
    gradient_ = gradient;
    selected_ = std::clamp(selected, 0, static_cast<int>(gradient_.stops.size()) - 1);
    update();
}

void GradientBar::SetColors(Color32 primary, Color32 secondary) {
    primary_ = primary;
    secondary_ = secondary;
    update();
}

QRect GradientBar::BarRect() const noexcept {
    return QRect(kMarkerHalfWidthPx + 1, kBarTopPx, std::max(1, width() - 2 * (kMarkerHalfWidthPx + 1)), kBarHeightPx);
}

double GradientBar::XForPosition(int position) const noexcept {
    const QRect bar = BarRect();
    return bar.left() + static_cast<double>(bar.width()) * position / kGradientPositionMax;
}

int GradientBar::PositionAt(double x) const noexcept {
    const QRect bar = BarRect();
    const double along = std::clamp((x - bar.left()) / bar.width(), 0.0, 1.0);
    return static_cast<int>(std::lround(along * kGradientPositionMax));
}

QSize GradientBar::sizeHint() const { return QSize(kPreferredWidthPx, kWidgetHeightPx); }

int GradientBar::StopAt(double x) const noexcept {
    int best = -1;
    double best_distance = kMarkerHalfWidthPx + 1;
    for (int i = 0; i < static_cast<int>(gradient_.stops.size()); ++i) {
        const double distance = std::abs(XForPosition(gradient_.stops[static_cast<size_t>(i)].position) - x);
        // Um em cima do outro: vale o escolhido, que está desenhado por cima.
        if (distance < best_distance || (distance == best_distance && i == selected_)) {
            best = i;
            best_distance = distance;
        }
    }
    return best;
}

void GradientBar::MoveSelected(int position) {
    auto& stops = gradient_.stops;
    auto at = static_cast<size_t>(selected_);
    const auto wanted = static_cast<uint16_t>(std::clamp(position, 0, kGradientPositionMax));
    if (stops[at].position == wanted) {
        return;
    }
    stops[at].position = wanted;
    while (at > 0 && stops[at - 1].position > wanted) {
        std::swap(stops[at], stops[at - 1]);
        --at;
    }
    while (at + 1 < stops.size() && stops[at + 1].position < wanted) {
        std::swap(stops[at], stops[at + 1]);
        ++at;
    }
    selected_ = static_cast<int>(at);
    update();
    emit stopsChanged();
}

void GradientBar::AddStop(int position) {
    if (gradient_.stops.size() >= kMaxGradientStops) {
        return;
    }
    const GradientSample here = SampleGradient(ResolveGradient(gradient_, primary_, secondary_),
                                               static_cast<double>(position) / kGradientPositionMax);
    GradientStop stop;
    stop.position = static_cast<uint16_t>(position);
    stop.color = Color32(here.color.r, here.color.g, here.color.b);
    stop.opacity = static_cast<uint8_t>(std::lround(here.opacity * kGradientOpaque));
    const auto after = std::upper_bound(gradient_.stops.begin(), gradient_.stops.end(), stop,
                                        [](const GradientStop& a, const GradientStop& b) { return a.position < b.position; });
    selected_ = static_cast<int>(after - gradient_.stops.begin());
    gradient_.stops.insert(after, stop);
    update();
    emit stopsChanged();
}

void GradientBar::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    const GradientRamp ramp = ResolveGradient(gradient_, primary_, secondary_);
    const QRect bar = BarRect();
    PaintGradientRamp(painter, bar, ramp);
    painter.setPen(QPen(ThemeColors::ToQColor(Theme::Active().colors.border.standard), kOutlinePx));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(bar.adjusted(0, 0, -1, -1));

    painter.setRenderHint(QPainter::Antialiasing, true);
    const auto draw_marker = [&](int index) {
        const double x = XForPosition(gradient_.stops[static_cast<size_t>(index)].position);
        QPainterPath marker(QPointF(x, kMarkerTopPx));
        marker.lineTo(x + kMarkerHalfWidthPx, kMarkerShoulderPx);
        marker.lineTo(x + kMarkerHalfWidthPx, kMarkerBottomPx);
        marker.lineTo(x - kMarkerHalfWidthPx, kMarkerBottomPx);
        marker.lineTo(x - kMarkerHalfWidthPx, kMarkerShoulderPx);
        marker.closeSubpath();
        const bool chosen = index == selected_;
        const Color32 color = ramp[static_cast<size_t>(index)].color;
        painter.setPen(QPen(chosen ? palette().color(QPalette::Highlight) : kMarkerOutline,
                            chosen ? kSelectedOutlinePx : kOutlinePx, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(kMarkerInnerLine);
        painter.drawPath(marker);
        painter.fillRect(QRectF(x - kMarkerHalfWidthPx + 2, kMarkerShoulderPx + 1, 2 * kMarkerHalfWidthPx - 4,
                                kMarkerBottomPx - kMarkerShoulderPx - 3),
                         QColor(color.r, color.g, color.b));
    };
    for (int i = 0; i < static_cast<int>(gradient_.stops.size()); ++i) {
        if (i != selected_) {
            draw_marker(i);
        }
    }
    draw_marker(selected_);
}

void GradientBar::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    const double x = event->position().x();
    const int hit = StopAt(x);
    if (hit >= 0) {
        dragging_ = true;
        selected_ = hit;
        update();
        emit selectionChanged();
    } else {
        const size_t before = gradient_.stops.size();
        AddStop(PositionAt(x));
        dragging_ = gradient_.stops.size() > before;   // o mesmo gesto já acerta a posição
    }
    event->accept();
}

void GradientBar::mouseMoveEvent(QMouseEvent* event) {
    if (dragging_) {
        MoveSelected(PositionAt(event->position().x()));
    }
}

void GradientBar::mouseReleaseEvent(QMouseEvent*) { dragging_ = false; }

void GradientBar::mouseDoubleClickEvent(QMouseEvent* event) {
    dragging_ = false;
    if (event->button() == Qt::LeftButton && StopAt(event->position().x()) >= 0) {
        emit colorRequested();
    }
}

} // namespace Draw
