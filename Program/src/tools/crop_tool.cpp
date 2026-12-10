#include "crop_tool.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

void CropTool::BeginDrag(Vec2 start_pt) noexcept {
    is_dragging_ = true;
    has_selection_ = false;
    start_pos_ = start_pt;
    end_pos_ = start_pt;
}

void CropTool::UpdateDrag(Vec2 current_pt) noexcept {
    if (!is_dragging_) {
        return;
    }
    end_pos_ = current_pt;
    has_selection_ = true;
}

void CropTool::EndDrag() noexcept {
    is_dragging_ = false;
    RectI r = SelectionRect();
    if (r.Width() < 4 || r.Height() < 4) {
        has_selection_ = false;
    }
}

RectI CropTool::SelectionRect() const noexcept {
    int32_t x0 = static_cast<int32_t>(std::floor(std::min(start_pos_.x, end_pos_.x)));
    int32_t y0 = static_cast<int32_t>(std::floor(std::min(start_pos_.y, end_pos_.y)));
    int32_t x1 = static_cast<int32_t>(std::ceil(std::max(start_pos_.x, end_pos_.x)));
    int32_t y1 = static_cast<int32_t>(std::ceil(std::max(start_pos_.y, end_pos_.y)));
    return RectI(x0, y0, x1, y1);
}

void CropTool::Clear() noexcept {
    is_dragging_ = false;
    has_selection_ = false;
}

Status CropTool::ExecuteCrop(Canvas& canvas) {
    if (!has_selection_) {
        return Status::InvalidParam;
    }
    RectI r = SelectionRect();

    int32_t clamped_x0 = std::clamp(r.x0, 0, canvas.Width() - 1);
    int32_t clamped_y0 = std::clamp(r.y0, 0, canvas.Height() - 1);
    int32_t clamped_x1 = std::clamp(r.x1, clamped_x0 + 1, canvas.Width());
    int32_t clamped_y1 = std::clamp(r.y1, clamped_y0 + 1, canvas.Height());

    RectI target(clamped_x0, clamped_y0, clamped_x1, clamped_y1);
    Clear();
    return canvas.Crop(target);
}

} // namespace Draw
