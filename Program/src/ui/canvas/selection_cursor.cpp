#include "selection_cursor.hpp"
#include <QPainter>
#include <QPixmap>

namespace Draw {

namespace {

constexpr int kCursorSize = 32;
constexpr int kHotspot = 10;
constexpr int kCrossArm = 8;
constexpr int kCrossGap = 2;
constexpr int kBadgeLeft = 18;
constexpr int kBadgeTop = 18;
constexpr int kBadgeSize = 11;
constexpr int kBadgeGlyphInset = 3;
constexpr int kOutlineWidth = 3;

void DrawCrossArms(QPainter& p) {
    const int c = kHotspot;
    p.drawLine(c - kCrossArm, c, c - kCrossGap, c);
    p.drawLine(c + kCrossGap, c, c + kCrossArm, c);
    p.drawLine(c, c - kCrossArm, c, c - kCrossGap);
    p.drawLine(c, c + kCrossGap, c, c + kCrossArm);
}

void DrawBadge(QPainter& p, SelectionCombineMode mode) {
    const QRect badge(kBadgeLeft, kBadgeTop, kBadgeSize, kBadgeSize);
    p.setPen(QPen(Qt::black, 1));
    p.setBrush(Qt::white);
    p.drawRect(badge);

    const int mid_x = badge.left() + kBadgeSize / 2;
    const int mid_y = badge.top() + kBadgeSize / 2;
    const int lo = kBadgeGlyphInset;
    const int hi = kBadgeSize - kBadgeGlyphInset;
    p.setPen(QPen(Qt::black, 1));
    p.drawLine(badge.left() + lo, mid_y, badge.left() + hi, mid_y);
    if (mode == SelectionCombineMode::Add) {
        p.drawLine(mid_x, badge.top() + lo, mid_x, badge.top() + hi);
    }
}

QCursor BuildCursor(SelectionCombineMode mode) {
    QPixmap pix(kCursorSize, kCursorSize);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, false);

    p.setPen(QPen(Qt::white, kOutlineWidth));
    DrawCrossArms(p);
    p.setPen(QPen(Qt::black, 1));
    DrawCrossArms(p);

    DrawBadge(p, mode);
    p.end();
    return QCursor(pix, kHotspot, kHotspot);
}

} // namespace

SelectionCombineMode CombineModeFromKeys(bool shift_held, bool ctrl_held) noexcept {
    if (shift_held) {
        return SelectionCombineMode::Add;
    }
    if (ctrl_held) {
        return SelectionCombineMode::Subtract;
    }
    return SelectionCombineMode::Replace;
}

QCursor SelectionCursor(SelectionCombineMode mode) {
    if (mode == SelectionCombineMode::Replace) {
        return QCursor(Qt::CrossCursor);
    }
    static const QCursor add_cursor = BuildCursor(SelectionCombineMode::Add);
    static const QCursor subtract_cursor = BuildCursor(SelectionCombineMode::Subtract);
    return (mode == SelectionCombineMode::Add) ? add_cursor : subtract_cursor;
}

} // namespace Draw
