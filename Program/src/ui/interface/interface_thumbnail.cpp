#include "interface_thumbnail.hpp"

#include "../theme/theme_spec.hpp"
#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <vector>

namespace Draw::Zones {

namespace {

constexpr double kSharp = 2.0;             // nítida também em tela com escala
constexpr QSizeF kScreen(1366.0, 768.0);   // a janela que a miniatura imita
constexpr QSizeF kSheet(1600.0, 1000.0);
constexpr double kCornerPx = 6.0;
constexpr double kSheetMarginPx = 3.0;
constexpr double kHiddenBarInset = 0.3;    // barra que se esconde aparece só no meio do lado
constexpr float kLineAlpha = 0.28f;
constexpr float kHiddenAlpha = 0.35f;
constexpr double kLinePx = 0.7;

// De fora para dentro, a mesma ordem em que a janela reparte o espaço.
constexpr std::array<ZoneId, kZoneCount> kFromOutside{
    ZoneId::Top1, ZoneId::Top2, ZoneId::Top3, ZoneId::Bottom, ZoneId::Left1,
    ZoneId::Left2, ZoneId::Right1, ZoneId::Right2, ZoneId::Float};

struct Area {
    QRectF rect;
    bool always_visible = true;
};

QRectF AreaOf(ZoneId id, int size, const QRectF& free) {
    QRectF area = free;
    if (id == ZoneId::Bottom || id == ZoneId::Float) {
        area.setTop(free.bottom() - size);
    } else if (IsHorizontal(id)) {
        area.setHeight(size);
    } else if (IsLeftSide(id)) {
        area.setWidth(size);
    } else {
        area.setLeft(free.right() - size);
    }
    return area;
}

QRectF Without(ZoneId id, int size, const QRectF& free) {
    if (id == ZoneId::Bottom) {
        return free.adjusted(0, 0, 0, -size);
    }
    if (IsHorizontal(id)) {
        return free.adjusted(0, size, 0, 0);
    }
    return IsLeftSide(id) ? free.adjusted(size, 0, 0, 0) : free.adjusted(0, 0, -size, 0);
}

// Reparte a janela imitada; devolve em `free` o que sobra para o desenho.
std::vector<Area> Split(const InterfaceSpec& spec, QRectF& free) {
    std::vector<Area> areas;
    for (const ZoneId id : kFromOutside) {
        const ZoneSpec& zone = spec.At(id);
        if (!zone.on) {
            continue;
        }
        const bool fixed = zone.ModeInUse() == ZoneMode::Fixed;
        QRectF rect = AreaOf(id, zone.size, free);
        if (fixed) {
            free = Without(id, zone.size, free);
        } else if (IsHorizontal(id)) {
            const double inset = rect.width() * kHiddenBarInset;
            rect.adjust(inset, 0, -inset, 0);
        }
        areas.push_back({rect, fixed || zone.ModeInUse() == ZoneMode::Floating});
    }
    return areas;
}

} // namespace

QPixmap InterfaceThumbnail(const InterfaceSpec& spec, const ThemeSpec& theme, const QSize& size, const QPixmap& art) {
    QPixmap picture(size * kSharp);
    picture.setDevicePixelRatio(kSharp);
    picture.fill(Qt::transparent);
    QPainter painter(&picture);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath round;
    round.addRoundedRect(QRectF(QPointF(), size), kCornerPx, kCornerPx);
    painter.setClipPath(round);
    painter.fillRect(QRect(QPoint(), size), QColor(theme.colors.surface.deep));

    const double sx = size.width() / kScreen.width();
    const double sy = size.height() / kScreen.height();
    const auto scaled = [sx, sy](const QRectF& r) {
        return QRectF(r.x() * sx, r.y() * sy, r.width() * sx, r.height() * sy);
    };
    QRectF free(QPointF(), kScreen);
    const std::vector<Area> areas = Split(spec, free);

    const QRectF room = scaled(free).adjusted(kSheetMarginPx, kSheetMarginPx, -kSheetMarginPx, -kSheetMarginPx);
    const QSizeF sheet = (art.isNull() ? kSheet : QSizeF(art.size())).scaled(room.size(), Qt::KeepAspectRatio);
    const QRectF place(room.center() - QPointF(sheet.width() / 2, sheet.height() / 2), sheet);
    if (art.isNull()) {
        painter.fillRect(place, Qt::white);
    } else {
        painter.drawPixmap(place, art, QRectF(art.rect()));
    }

    QColor line(theme.colors.text.primary);
    line.setAlphaF(kLineAlpha);
    for (const Area& area : areas) {
        QColor fill(theme.colors.surface.window);
        fill.setAlphaF(area.always_visible ? 1.0f : kHiddenAlpha);
        painter.setBrush(fill);
        painter.setPen(area.always_visible ? QPen(line, kLinePx)
                                           : QPen(QColor(theme.colors.brand.primary), 1, Qt::DotLine));
        painter.drawRect(scaled(area.rect));
    }
    return picture;
}

} // namespace Draw::Zones
