#include "brush_icon_factory.hpp"
#include "../qt_bridge/brush_tip_qt_adapter.hpp"
#include "../../brush/brush_preset.hpp"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kPresetIconWidth = 36;
constexpr int kPresetIconHeight = 20;
constexpr int kPresetTipThumbSize = 18;
constexpr int kPresetTipLeftX = 1;
constexpr int kPresetTipRightX = 17;
constexpr int kPresetTipY = 1;

constexpr int kStrokeStartX = 3;
constexpr int kStrokeStartY = 14;
constexpr int kStrokeCtrl1X = 11;
constexpr int kStrokeCtrl1Y = 4;
constexpr int kStrokeCtrl2X = 25;
constexpr int kStrokeCtrl2Y = 16;
constexpr int kStrokeEndX = 33;
constexpr int kStrokeEndY = 6;

constexpr double kStrokeWidthScale = 0.25;
constexpr double kStrokeMinWidth = 1.5;
constexpr int kStrokeMaxWidth = 7;

QColor PresetStrokeColor(BrushPaintMode mode) {
    switch (mode) {
    case BrushPaintMode::Eraser:
        return QColor(255, 130, 150);
    case BrushPaintMode::WaterColor:
        return QColor(130, 200, 255, 200);
    case BrushPaintMode::Marker:
        return QColor(255, 220, 100, 160);
    default:
        return QColor(230, 238, 248);
    }
}

} // namespace

QIcon BrushIconFactory::GetPresetIcon(const BrushPreset& preset) {
    QPixmap pix(kPresetIconWidth, kPresetIconHeight);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    if (preset.params.custom_tip) {
        const QImage tip_img = BrushTipToQImage(*preset.params.custom_tip);
        if (!tip_img.isNull()) {
            const QImage scaled = tip_img.scaled(
                kPresetTipThumbSize,
                kPresetTipThumbSize,
                Qt::KeepAspectRatio,
                Qt::SmoothTransformation);
            p.drawImage(kPresetTipLeftX, kPresetTipY, scaled);
            p.drawImage(kPresetTipRightX, kPresetTipY, scaled);
            return QIcon(pix);
        }
    }

    QPainterPath path;
    path.moveTo(kStrokeStartX, kStrokeStartY);
    path.cubicTo(kStrokeCtrl1X, kStrokeCtrl1Y, kStrokeCtrl2X, kStrokeCtrl2Y, kStrokeEndX, kStrokeEndY);

    const double pen_width = std::clamp(
        preset.params.size * kStrokeWidthScale,
        kStrokeMinWidth,
        static_cast<double>(kStrokeMaxWidth));
    p.setPen(QPen(
        PresetStrokeColor(preset.params.mode),
        pen_width,
        Qt::SolidLine,
        Qt::RoundCap,
        Qt::RoundJoin));
    p.drawPath(path);
    return QIcon(pix);
}

} // namespace Draw
