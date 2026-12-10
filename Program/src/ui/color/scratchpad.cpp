#include "scratchpad.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

Scratchpad::Scratchpad(int32_t width, int32_t height) noexcept
    : width_(width), height_(height) {
    pixels_.resize(static_cast<size_t>(width_) * static_cast<size_t>(height_), Color32::White());
}

void Scratchpad::Clear() noexcept {
    std::fill(pixels_.begin(), pixels_.end(), Color32::White());
}

void Scratchpad::PaintDab(Vec2 pos, double radius, Color32 color, double opacity) noexcept {
    if (pixels_.empty()) {
        return;
    }

    int32_t min_x = std::max(0, static_cast<int32_t>(std::floor(pos.x - radius)));
    int32_t max_x = std::min(width_ - 1, static_cast<int32_t>(std::ceil(pos.x + radius)));
    int32_t min_y = std::max(0, static_cast<int32_t>(std::floor(pos.y - radius)));
    int32_t max_y = std::min(height_ - 1, static_cast<int32_t>(std::ceil(pos.y + radius)));

    double r2 = radius * radius;
    double op = std::clamp(opacity, 0.0, 1.0);

    for (int32_t y = min_y; y <= max_y; ++y) {
        double dy = static_cast<double>(y) - pos.y;
        double dy2 = dy * dy;
        size_t row_idx = static_cast<size_t>(y) * width_;

        for (int32_t x = min_x; x <= max_x; ++x) {
            double dx = static_cast<double>(x) - pos.x;
            double dist2 = dx * dx + dy2;
            if (dist2 > r2) {
                continue;
            }

            double falloff = 1.0 - (std::sqrt(dist2) / radius);
            double alpha = op * falloff;
            double inv_alpha = 1.0 - alpha;

            Color32& dst = pixels_[row_idx + x];
            dst.r = static_cast<uint8_t>(std::clamp(color.r * alpha + dst.r * inv_alpha, 0.0, 255.0));
            dst.g = static_cast<uint8_t>(std::clamp(color.g * alpha + dst.g * inv_alpha, 0.0, 255.0));
            dst.b = static_cast<uint8_t>(std::clamp(color.b * alpha + dst.b * inv_alpha, 0.0, 255.0));
        }
    }
}

Color32 Scratchpad::SampleColor(Vec2 pos) const noexcept {
    int32_t x = static_cast<int32_t>(std::clamp(std::round(pos.x), 0.0, static_cast<double>(width_ - 1)));
    int32_t y = static_cast<int32_t>(std::clamp(std::round(pos.y), 0.0, static_cast<double>(height_ - 1)));
    return pixels_[static_cast<size_t>(y) * width_ + x];
}

} // namespace Draw
