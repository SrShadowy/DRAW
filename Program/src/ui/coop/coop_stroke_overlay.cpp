#include "coop_stroke_overlay.hpp"

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr double kPixelCenter = 0.5;
constexpr double kMinStrokeWidthPx = 1.0;
constexpr int kChannelShift = 8;
constexpr uint32_t kChannelMask = 0xFFu;
constexpr int kPreviewAlpha = 200;
constexpr int kEraserPreviewAlpha = 140;
constexpr int kEraserGray = 220;
constexpr int kRefShift = 32;
constexpr std::size_t kMaxPointsPerStroke = 8192;

QColor ToPreviewColor(uint32_t rgba, bool is_eraser) {
    if (is_eraser) {
        return QColor(kEraserGray, kEraserGray, kEraserGray, kEraserPreviewAlpha);
    }
    const int r = static_cast<int>((rgba >> (3 * kChannelShift)) & kChannelMask);
    const int g = static_cast<int>((rgba >> (2 * kChannelShift)) & kChannelMask);
    const int b = static_cast<int>((rgba >> kChannelShift) & kChannelMask);
    const int a = static_cast<int>(rgba & kChannelMask);
    const int alpha = a > 0 ? std::min(a, kPreviewAlpha) : kPreviewAlpha;
    return QColor(r, g, b, alpha);
}

// A linha do traço na tela; com `copy`, a linha como essa cópia da simetria a pinta.
void DrawPolyline(QPainter& painter, const QTransform& canvas_to_screen, const std::vector<QPointF>& points,
                  const StrokeCopy* copy, Vec2 center) {
    const auto on_screen = [&](const QPointF& point) {
        if (!copy) {
            return canvas_to_screen.map(point);
        }
        const Vec2 mapped = copy->Apply(Vec2(point.x(), point.y()), center);
        return canvas_to_screen.map(QPointF(mapped.x, mapped.y));
    };
    if (points.size() == 1) {
        painter.drawPoint(on_screen(points.front()));
        return;
    }
    QPainterPath path;
    path.moveTo(on_screen(points.front()));
    for (std::size_t i = 1; i < points.size(); ++i) {
        path.lineTo(on_screen(points[i]));
    }
    painter.drawPath(path);
}

} // namespace

uint64_t CoopStrokeOverlay::MakeKey(uint16_t author, uint32_t client_ref) noexcept {
    return (static_cast<uint64_t>(author) << kRefShift) | static_cast<uint64_t>(client_ref);
}

void CoopStrokeOverlay::Begin(uint16_t author, uint32_t client_ref, double size_px,
                              uint32_t color_rgba, bool is_eraser, const StrokeCopies& copies) {
    if (author == 0 || client_ref == 0) {
        return;
    }
    Entry& entry = strokes_[MakeKey(author, client_ref)];
    entry.author = author;
    entry.client_ref = client_ref;
    entry.size_px = std::max(kMinStrokeWidthPx, size_px);
    entry.color_rgba = color_rgba;
    entry.is_eraser = is_eraser;
    entry.ended = false;
    entry.points.clear();
    entry.copies = copies;
    entry.last_update.start();
}

void CoopStrokeOverlay::AddPoints(uint16_t author, uint32_t client_ref,
                                  const std::vector<StrokePoint>& points) {
    const auto it = strokes_.find(MakeKey(author, client_ref));
    if (it == strokes_.end() || points.empty()) {
        return;
    }
    Entry& entry = it->second;
    entry.last_update.start();
    const std::size_t remaining = entry.points.size() < kMaxPointsPerStroke
                                      ? kMaxPointsPerStroke - entry.points.size()
                                      : 0;
    const std::size_t count = std::min(remaining, points.size());
    entry.points.reserve(entry.points.size() + count);
    for (std::size_t i = 0; i < count; ++i) {
        entry.points.emplace_back(points[i].pos.x + kPixelCenter, points[i].pos.y + kPixelCenter);
    }
}

void CoopStrokeOverlay::End(uint16_t author, uint32_t client_ref) {
    const auto it = strokes_.find(MakeKey(author, client_ref));
    if (it == strokes_.end()) {
        return;
    }
    it->second.ended = true;
    it->second.last_update.start();
}

void CoopStrokeOverlay::ClearCommitted(uint16_t author, uint32_t client_ref) {
    strokes_.erase(MakeKey(author, client_ref));
}

void CoopStrokeOverlay::RemovePeer(uint16_t author) {
    for (auto it = strokes_.begin(); it != strokes_.end();) {
        if (it->second.author == author) {
            it = strokes_.erase(it);
        } else {
            ++it;
        }
    }
}

void CoopStrokeOverlay::Clear() noexcept {
    strokes_.clear();
    bound_ = nullptr;
}

bool CoopStrokeOverlay::HasActiveStroke(uint16_t author, uint32_t client_ref) const noexcept {
    return strokes_.find(MakeKey(author, client_ref)) != strokes_.end();
}

void CoopStrokeOverlay::Draw(QPainter& painter, const QTransform& canvas_to_screen,
                             const Canvas* current) const {
    if (!bound_ || current != bound_ || strokes_.empty()) {
        return;
    }
    const double zoom = std::hypot(canvas_to_screen.m11(), canvas_to_screen.m12());
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    for (const auto& [key, entry] : strokes_) {
        if (entry.points.empty() || entry.last_update.elapsed() > kStaleStrokeMs) {
            continue;
        }
        const double width = std::max(kMinStrokeWidthPx, entry.size_px * zoom);
        QPen pen(ToPreviewColor(entry.color_rgba, entry.is_eraser), width, Qt::SolidLine,
                 Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        // Os pontos guardados estão no centro do pixel; o centro das cópias acompanha.
        const Vec2 center = entry.copies.center + Vec2(kPixelCenter, kPixelCenter);
        DrawPolyline(painter, canvas_to_screen, entry.points, nullptr, center);
        for (const StrokeCopy& copy : entry.copies.copies) {
            DrawPolyline(painter, canvas_to_screen, entry.points, &copy, center);
        }
    }
    painter.restore();
}

} // namespace Draw
