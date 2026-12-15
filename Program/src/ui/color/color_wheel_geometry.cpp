#include "color_wheel_geometry.hpp"
#include "../../core/base/types.hpp"
#include <algorithm>
#include <cmath>

namespace Draw::ColorWheelGeometry {

namespace {

// Abaixo disto o valor (ou a distância ao centro) é tratado como zero: a divisão não faz sentido.
constexpr double kEpsilon = 1e-9;

struct Weights {
    double hue = 0;
    double white = 0;
    double black = 0;
};

// A matiz é guardada em float pelo widget: o teto precisa continuar abaixo de 360 depois da conversão.
[[nodiscard]] double ClampHue(double hue_deg) noexcept {
    const double max_hue = std::nextafter(static_cast<float>(kFullTurnDeg), float{0});
    return std::clamp(hue_deg, double{0}, max_hue);
}

[[nodiscard]] QPointF PolarPoint(QPointF center, double radius, double angle_deg) noexcept {
    const double rad = DegToRad(angle_deg);
    return QPointF(center.x() + radius * std::cos(rad), center.y() - radius * std::sin(rad));
}

[[nodiscard]] Weights Barycentric(const Triangle& t, QPointF p) noexcept {
    const double denom = (t.white.y() - t.black.y()) * (t.hue.x() - t.black.x()) +
                         (t.black.x() - t.white.x()) * (t.hue.y() - t.black.y());
    if (std::abs(denom) < kEpsilon) {
        return Weights{0, 0, 1};
    }
    Weights w;
    w.hue = ((t.white.y() - t.black.y()) * (p.x() - t.black.x()) +
             (t.black.x() - t.white.x()) * (p.y() - t.black.y())) / denom;
    w.white = ((t.black.y() - t.hue.y()) * (p.x() - t.black.x()) +
               (t.hue.x() - t.black.x()) * (p.y() - t.black.y())) / denom;
    w.black = 1 - w.hue - w.white;
    return w;
}

[[nodiscard]] QPointF ClosestOnSegment(QPointF a, QPointF b, QPointF p) noexcept {
    const QPointF ab = b - a;
    const double length2 = ab.x() * ab.x() + ab.y() * ab.y();
    if (length2 < kEpsilon) {
        return a;
    }
    const QPointF ap = p - a;
    const double t = std::clamp((ap.x() * ab.x() + ap.y() * ab.y()) / length2, double{0}, double{1});
    return a + ab * t;
}

[[nodiscard]] double Distance2(QPointF a, QPointF b) noexcept {
    const QPointF d = a - b;
    return d.x() * d.x() + d.y() * d.y();
}

[[nodiscard]] QRectF CenteredSquare(QPointF center, double side) noexcept {
    return QRectF(center.x() - side / 2, center.y() - side / 2, side, side);
}

void LayoutSideBar(Layout& layout) noexcept {
    const QRectF& wheel = layout.wheel;
    layout.side_bar = QRectF(wheel.right() - kSideBarWidthPx, wheel.top(), kSideBarWidthPx, wheel.height());
}

} // namespace

bool HasHueRing(ColorWheelShape shape) noexcept {
    return shape == ColorWheelShape::RingSquare || shape == ColorWheelShape::Triangle;
}

bool HasSideBar(ColorWheelShape shape) noexcept {
    return shape == ColorWheelShape::Square || shape == ColorWheelShape::Disc;
}

Layout ComputeLayout(QSizeF widget_size, ColorWheelShape shape) noexcept {
    Layout layout;
    const double available_height =
        std::max(kMinWheelSidePx, widget_size.height() - kHeaderHeightPx - kBottomMarginPx);
    const double side =
        std::max(kMinWheelSidePx, std::min(widget_size.width() - kSideMarginsPx, available_height));
    const double radius = side / 2 - kWheelInsetPx;
    layout.center = QPointF(widget_size.width() / 2, kHeaderHeightPx + available_height / 2);
    layout.wheel = CenteredSquare(layout.center, radius * 2);

    if (HasHueRing(shape)) {
        layout.ring_outer = radius;
        layout.ring_inner = radius - kHueRingWidthPx;
    }
    const double main_width = layout.wheel.width() - kSideBarWidthPx - kSideBarGapPx;

    switch (shape) {
        case ColorWheelShape::RingSquare:
            layout.sv_rect = CenteredSquare(layout.center, layout.ring_inner * kSvSquareFactor);
            break;
        case ColorWheelShape::Triangle: {
            const double triangle_radius = layout.ring_inner - kTriangleGapPx;
            layout.triangle.hue = PolarPoint(layout.center, triangle_radius, kTriangleHueVertexDeg);
            layout.triangle.white = PolarPoint(layout.center, triangle_radius, kTriangleWhiteVertexDeg);
            layout.triangle.black = PolarPoint(layout.center, triangle_radius, kTriangleBlackVertexDeg);
            break;
        }
        case ColorWheelShape::Square:
            LayoutSideBar(layout);
            layout.sv_rect = QRectF(layout.wheel.left(), layout.wheel.top(), main_width, layout.wheel.height());
            break;
        case ColorWheelShape::Disc:
            LayoutSideBar(layout);
            layout.disc_radius = main_width / 2;
            layout.disc_center = QPointF(layout.wheel.left() + layout.disc_radius, layout.center.y());
            break;
    }
    return layout;
}

QPointF TrianglePoint(const Triangle& triangle, double sat, double val) noexcept {
    const double hue_weight = sat * val;
    const double white_weight = val * (1 - sat);
    const double black_weight = 1 - val;
    return triangle.hue * hue_weight + triangle.white * white_weight + triangle.black * black_weight;
}

QPointF ClampToTriangle(const Triangle& triangle, QPointF point) noexcept {
    const Weights w = Barycentric(triangle, point);
    if (w.hue >= 0 && w.white >= 0 && w.black >= 0) {
        return point;
    }
    QPointF best = ClosestOnSegment(triangle.hue, triangle.white, point);
    for (const QPointF candidate : {ClosestOnSegment(triangle.white, triangle.black, point),
                                    ClosestOnSegment(triangle.black, triangle.hue, point)}) {
        if (Distance2(candidate, point) < Distance2(best, point)) {
            best = candidate;
        }
    }
    return best;
}

void TriangleSatVal(const Triangle& triangle, QPointF point, double fallback_sat,
                    double& out_sat, double& out_val) noexcept {
    const Weights w = Barycentric(triangle, ClampToTriangle(triangle, point));
    out_val = std::clamp(w.hue + w.white, double{0}, double{1});
    out_sat = (out_val > kEpsilon) ? std::clamp(w.hue / out_val, double{0}, double{1}) : fallback_sat;
}

QPointF DiscPoint(QPointF center, double radius, double hue_deg, double sat) noexcept {
    return PolarPoint(center, radius * sat, hue_deg);
}

void DiscHueSat(QPointF center, double radius, QPointF point, double fallback_hue_deg,
                double& out_hue_deg, double& out_sat) noexcept {
    const double distance = std::sqrt(Distance2(center, point));
    if (distance < kEpsilon || radius < kEpsilon) {
        out_hue_deg = fallback_hue_deg;
        out_sat = 0;
        return;
    }
    out_hue_deg = AngleDeg(center, point);
    out_sat = std::min(double{1}, distance / radius);
}

double AngleDeg(QPointF center, QPointF point) noexcept {
    double deg = RadToDeg(std::atan2(center.y() - point.y(), point.x() - center.x()));
    if (deg < 0) {
        deg += kFullTurnDeg;
    }
    return ClampHue(deg);
}

double BarFraction(const QRectF& bar, QPointF point) noexcept {
    if (bar.height() < kEpsilon) {
        return 0;
    }
    return std::clamp((point.y() - bar.top()) / bar.height(), double{0}, double{1});
}

double HueFromFraction(double fraction) noexcept {
    return ClampHue(fraction * kFullTurnDeg);
}

QPointF MainIndicator(const Layout& layout, ColorWheelShape shape, const Hsv& color) noexcept {
    switch (shape) {
        case ColorWheelShape::Triangle:
            return TrianglePoint(layout.triangle, color.sat, color.val);
        case ColorWheelShape::Disc:
            return DiscPoint(layout.disc_center, layout.disc_radius, color.hue_deg, color.sat);
        case ColorWheelShape::RingSquare:
        case ColorWheelShape::Square:
            break;
    }
    const QRectF& sv = layout.sv_rect;
    return QPointF(sv.left() + color.sat * sv.width(), sv.top() + (1 - color.val) * sv.height());
}

QPointF SecondaryIndicator(const Layout& layout, ColorWheelShape shape, const Hsv& color) noexcept {
    if (HasHueRing(shape)) {
        return PolarPoint(layout.center, (layout.ring_outer + layout.ring_inner) / 2, color.hue_deg);
    }
    const QRectF& bar = layout.side_bar;
    const double fraction = (shape == ColorWheelShape::Square) ? color.hue_deg / kFullTurnDeg : 1 - color.val;
    return QPointF(bar.center().x(), bar.top() + fraction * bar.height());
}

} // namespace Draw::ColorWheelGeometry
