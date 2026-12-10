#include "coop_cursor_overlay.hpp"

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>

namespace Draw {

namespace {

constexpr double kArrowLength = 16.0;     // px de tela
constexpr double kArrowWidth = 10.0;
constexpr double kOutlineWidth = 1.5;
// Entalhe da seta, em fracao da largura/comprimento (formato de ponteiro de mouse).
constexpr double kArrowNotchX = 0.4;
constexpr double kArrowNotchY = 0.72;
constexpr double kPixelCenter = 0.5;
constexpr double kLabelOffsetX = 12.0;
constexpr double kLabelOffsetY = 18.0;
constexpr int kLabelPaddingX = 5;
constexpr int kLabelPaddingY = 2;
constexpr double kLabelRadius = 4.0;
constexpr int kChannelShift = 8;
constexpr uint32_t kChannelMask = 0xFFu;

QColor ToQColor(uint32_t rgba) {
    return QColor(static_cast<int>((rgba >> (3 * kChannelShift)) & kChannelMask),
                  static_cast<int>((rgba >> (2 * kChannelShift)) & kChannelMask),
                  static_cast<int>((rgba >> kChannelShift) & kChannelMask));
}

void DrawArrow(QPainter& painter, QPointF tip, const QColor& fill) {
    QPainterPath arrow;
    arrow.moveTo(tip);
    arrow.lineTo(tip + QPointF(0.0, kArrowLength));
    arrow.lineTo(tip + QPointF(kArrowWidth * kArrowNotchX, kArrowLength * kArrowNotchY));
    arrow.lineTo(tip + QPointF(kArrowWidth, kArrowLength * kArrowNotchY));
    arrow.closeSubpath();
    painter.setPen(QPen(Qt::white, kOutlineWidth));
    painter.setBrush(fill);
    painter.drawPath(arrow);
}

void DrawLabel(QPainter& painter, QPointF tip, const QString& nick, const QColor& fill) {
    const QFontMetrics metrics(painter.font());
    const QRect text = metrics.boundingRect(nick);
    const QRectF box(tip.x() + kLabelOffsetX, tip.y() + kLabelOffsetY,
                     text.width() + 2 * kLabelPaddingX, text.height() + 2 * kLabelPaddingY);
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    painter.drawRoundedRect(box, kLabelRadius, kLabelRadius);
    painter.setPen(Qt::white);
    painter.drawText(box, Qt::AlignCenter, nick);
}

} // namespace

void CoopCursorOverlay::Upsert(uint16_t peer_id, Vec2 canvas_pos, uint32_t color_rgba,
                               const QString& nick, bool visible) {
    Entry& e = cursors_[peer_id];
    e.pos = canvas_pos;
    e.color_rgba = color_rgba;
    e.nick = nick;
    e.visible = visible;
    e.last_update.start();
}

void CoopCursorOverlay::Remove(uint16_t peer_id) {
    cursors_.erase(peer_id);
}

void CoopCursorOverlay::Clear() noexcept {
    cursors_.clear();
    bound_ = nullptr;
}

void CoopCursorOverlay::Draw(QPainter& painter, const QTransform& canvas_to_screen,
                             const Canvas* current) const {
    if (!bound_ || current != bound_ || cursors_.empty()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    for (const auto& [peer_id, e] : cursors_) {
        if (!e.visible || e.last_update.elapsed() > kStaleCursorMs) {
            continue;
        }
        // Pixel do canvas -> centro do pixel -> tela.
        const QPointF tip = canvas_to_screen.map(QPointF(e.pos.x + kPixelCenter, e.pos.y + kPixelCenter));
        const QColor fill = ToQColor(e.color_rgba);
        DrawArrow(painter, tip, fill);
        DrawLabel(painter, tip, e.nick, fill);
    }
    painter.restore();
}

} // namespace Draw
