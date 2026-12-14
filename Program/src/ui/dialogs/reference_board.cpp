#include "reference_board.hpp"

#include <algorithm>
#include <utility>

namespace Draw {

std::optional<size_t> ReferenceBoard::Add(const QImage& image, const QPointF& center) {
    if (image.isNull()) {
        return std::nullopt;
    }
    items_.push_back(Item{image, center, 1.0, 0.0});
    return items_.size() - 1;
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

bool ReferenceBoard::Contains(const Item& item, const QPointF& board_point) noexcept {
    if (item.image.isNull() || item.scale <= 0.0) {
        return false;
    }
    const QPointF local =
        RotateReferencePoint(-item.rotation_deg, board_point - item.center) / item.scale;
    const double half_w = static_cast<double>(item.image.width()) * 0.5;
    const double half_h = static_cast<double>(item.image.height()) * 0.5;
    return std::abs(local.x()) <= half_w && std::abs(local.y()) <= half_h;
}

int ReferenceBoard::HitTest(const QPointF& board_point) const noexcept {
    for (size_t i = items_.size(); i-- > 0;) {
        if (Contains(items_[i], board_point)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

QColor ReferenceBoard::ColorAt(const QPointF& board_point) const {
    for (size_t i = items_.size(); i-- > 0;) {
        const Item& item = items_[i];
        if (!Contains(item, board_point)) {
            continue;
        }
        const QPointF local =
            RotateReferencePoint(-item.rotation_deg, board_point - item.center) / item.scale;
        const double x = local.x() + static_cast<double>(item.image.width()) * 0.5;
        const double y = local.y() + static_cast<double>(item.image.height()) * 0.5;
        return item.image.pixelColor(static_cast<int>(x), static_cast<int>(y));
    }
    return {};
}

QRectF ReferenceBoard::Bounds() const noexcept {
    bool has_point = false;
    double min_x = 0.0;
    double min_y = 0.0;
    double max_x = 0.0;
    double max_y = 0.0;
    for (const Item& item : items_) {
        if (item.image.isNull()) {
            continue;
        }
        const double half_w = static_cast<double>(item.image.width()) * 0.5 * item.scale;
        const double half_h = static_cast<double>(item.image.height()) * 0.5 * item.scale;
        const QPointF corners[4] = {
            QPointF(-half_w, -half_h), QPointF(half_w, -half_h),
            QPointF(half_w, half_h),   QPointF(-half_w, half_h)
        };
        for (const QPointF& corner : corners) {
            const QPointF point = item.center + RotateReferencePoint(item.rotation_deg, corner);
            if (!has_point) {
                min_x = max_x = point.x();
                min_y = max_y = point.y();
                has_point = true;
            } else {
                min_x = std::min(min_x, point.x());
                min_y = std::min(min_y, point.y());
                max_x = std::max(max_x, point.x());
                max_y = std::max(max_y, point.y());
            }
        }
    }
    if (!has_point) {
        return {};
    }
    return QRectF(min_x, min_y, max_x - min_x, max_y - min_y);
}

} // namespace Draw
