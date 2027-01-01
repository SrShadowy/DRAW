#include "reference_board.hpp"

#include <QPainterPath>
#include <QPainterPathStroker>
#include <algorithm>
#include <utility>

namespace Draw {

std::optional<size_t> ReferenceBoard::Add(const QImage& image, const QPointF& center) {
    if (image.isNull()) {
        return std::nullopt;
    }
    Item item;
    item.image = image;
    item.name = image.text(QLatin1String(kReferenceNameKey));
    item.center = center;
    return Insert(std::move(item));
}

std::optional<size_t> ReferenceBoard::Insert(Item item) {
    if (item.Size().isEmpty()) {
        return std::nullopt;
    }
    items_.push_back(std::move(item));
    return items_.size() - 1;
}

void ReferenceBoard::Replace(size_t index, Item item) {
    if (index < items_.size()) {
        items_[index] = std::move(item);
    }
}

void ReferenceBoard::Remove(size_t index) {
    if (index >= items_.size()) {
        return;
    }
    items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(index));
}

size_t ReferenceBoard::BringToFront(size_t index) {
    if (index >= items_.size() || index + 1 == items_.size()) {
        return index;
    }
    Item item = std::move(items_[index]);
    items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(index));
    items_.push_back(std::move(item));
    return items_.size() - 1;
}

void ReferenceBoard::Move(size_t index, const QPointF& delta) {
    if (index < items_.size()) {
        items_[index].center += delta;
    }
}

void ReferenceBoard::Scale(size_t index, double scale, const QPointF& anchor) {
    if (index >= items_.size()) {
        return;
    }
    Item& item = items_[index];
    const double new_scale = std::clamp(scale, kMinItemScale, kMaxItemScale);
    if (new_scale == item.scale) {
        return;
    }
    const QPointF local =
        RotateReferencePoint(-item.rotation_deg, anchor - item.center) / item.scale;
    item.center = anchor - RotateReferencePoint(item.rotation_deg, local * new_scale);
    item.scale = new_scale;
}

void ReferenceBoard::Rotate(size_t index, double degrees) {
    if (index < items_.size()) {
        items_[index].rotation_deg = NormalizeReferenceAngle(degrees);
    }
}

void ReferenceBoard::Place(size_t index, const QPointF& center, double scale, double degrees) {
    if (index < items_.size()) {
        items_[index].center = center;
        items_[index].scale = std::clamp(scale, kMinItemScale, kMaxItemScale);
        items_[index].rotation_deg = NormalizeReferenceAngle(degrees);
    }
}

int ReferenceBoard::HitTest(const QPointF& board_point) const noexcept {
    for (size_t i = items_.size(); i-- > 0;) {
        if (ReferenceCovers(items_[i], board_point)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

QColor ReferenceBoard::ColorAt(const QPointF& board_point) const {
    const int hit = HitTest(board_point);
    if (hit < 0) {
        return {};
    }
    const Item& item = items_[static_cast<size_t>(hit)];
    return ReferenceColorAt(item, ReferenceUvAt(item, board_point));
}

QRectF ReferenceBoard::ItemBounds(size_t index) const noexcept {
    if (index >= items_.size()) {
        return {};
    }
    const Item& item = items_[index];
    const double width = item.Size().width() * item.scale;
    const double height = item.Size().height() * item.scale;
    const double rad = item.rotation_deg * kReferenceDegToRad;
    const double cos_a = std::abs(std::cos(rad));
    const double sin_a = std::abs(std::sin(rad));
    const QSizeF size(width * cos_a + height * sin_a, width * sin_a + height * cos_a);
    return QRectF(item.center - QPointF(size.width() / 2, size.height() / 2), size);
}

QRectF ReferenceBoard::Bounds() const noexcept {
    QRectF all;
    for (size_t i = 0; i < items_.size(); ++i) {
        all = all.united(ItemBounds(i));
    }
    for (const Scribble& scribble : scribbles_) {
        all = all.united(scribble.points.boundingRect());
    }
    return all;
}

void ReferenceBoard::BeginScribble(const QColor& color, double width, const QPointF& at) {
    scribbles_.push_back({color, width, QPolygonF{at}});
}

void ReferenceBoard::ExtendScribble(const QPointF& to) {
    if (!scribbles_.empty()) {
        scribbles_.back().points.append(to);
    }
}

void ReferenceBoard::RemoveScribble(size_t index) {
    if (index < scribbles_.size()) {
        scribbles_.erase(scribbles_.begin() + static_cast<std::ptrdiff_t>(index));
    }
}

void ReferenceBoard::MoveScribbles(const QPointF& delta) {
    for (Scribble& scribble : scribbles_) {
        scribble.points.translate(delta);
    }
}

int ReferenceBoard::ScribbleNear(const QPointF& board_point, double reach) const {
    for (size_t i = scribbles_.size(); i-- > 0;) {
        QPainterPathStroker thick;
        thick.setWidth(scribbles_[i].width + 2 * reach);
        QPainterPath path;
        path.addPolygon(scribbles_[i].points);
        if (thick.createStroke(path).contains(board_point)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

} // namespace Draw
