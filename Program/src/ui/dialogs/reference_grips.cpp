#include "reference_grips.hpp"

#include "../theme/theme.hpp"
#include <QLineF>
#include <QPainter>

namespace Draw {

namespace {

constexpr double kGripReachPx = 14;   // folga para acertar com a caneta
constexpr double kCornerSidePx = 10;
constexpr double kCornerRadiusPx = 3;
constexpr double kTurnRadiusPx = 9;
constexpr double kTurnArcRadiusPx = 4;
constexpr int kTurnArcStart = 30 * 16;    // o Qt conta em 1/16 de grau
constexpr int kTurnArcSpan = 270 * 16;
constexpr double kLineWidthPx = 2;
constexpr double kTurnStepDeg = 15;
constexpr double kRightAngleDeg = 90;
constexpr double kRightAnglePullDeg = 2;

bool Near(const QPointF& a, const QPointF& b) {
    return QLineF(a, b).length() <= kGripReachPx;
}

} // namespace

ReferenceGrips::Hit ReferenceGrips::At(const QPointF& view_pos) const {
    for (size_t i = 0; i < corners.size(); ++i) {
        if (Near(corners[i], view_pos)) {
            return {Kind::Corner, i};
        }
    }
    return Near(turn, view_pos) ? Hit{Kind::Turn, 0} : Hit{};
}

void ReferenceGrips::Paint(QPainter& painter) const {
    const ThemePalette& colors = Theme::Active().colors;
    const QColor accent(colors.brand.primary_action);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(accent, kLineWidthPx));
    painter.setBrush(Qt::NoBrush);
    painter.drawPolygon(corners.data(), static_cast<int>(corners.size()));
    painter.setBrush(QColor(colors.text.on_accent));
    for (const QPointF& corner : corners) {
        const QRectF box(corner.x() - kCornerSidePx / 2, corner.y() - kCornerSidePx / 2, kCornerSidePx, kCornerSidePx);
        painter.drawRoundedRect(box, kCornerRadiusPx, kCornerRadiusPx);
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(accent);
    painter.drawEllipse(turn, kTurnRadiusPx, kTurnRadiusPx);
    painter.setPen(QPen(QColor(colors.text.on_accent), kLineWidthPx));
    const QPointF reach(kTurnArcRadiusPx, kTurnArcRadiusPx);
    painter.drawArc(QRectF(turn - reach, turn + reach), kTurnArcStart, kTurnArcSpan);
}

QPointF ReferenceCorner(const ReferenceBoard::Item& item, size_t corner) {
    const double x = corner == 0 || corner == 3 ? -1 : 1;
    const double y = corner < 2 ? -1 : 1;
    const QPointF half(item.Size().width() * item.scale / 2 * x, item.Size().height() * item.scale / 2 * y);
    return item.center + RotateReferencePoint(item.rotation_deg, half);
}

double SnapReferenceTurn(double degrees, bool steps) {
    if (steps) {
        return std::round(degrees / kTurnStepDeg) * kTurnStepDeg;
    }
    const double right = std::round(degrees / kRightAngleDeg) * kRightAngleDeg;
    return std::abs(degrees - right) < kRightAnglePullDeg ? right : degrees;
}

} // namespace Draw
