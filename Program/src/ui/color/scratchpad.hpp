#pragma once

#include "../../core/base/types.hpp"
#include <vector>

namespace Draw {

// Bloco de Rascunho de Cores (Scratchpad)
class Scratchpad {
public:
    Scratchpad(int32_t width = 256, int32_t height = 256) noexcept;
    ~Scratchpad() noexcept = default;

    [[nodiscard]] int32_t Width() const noexcept { return width_; }
    [[nodiscard]] int32_t Height() const noexcept { return height_; }

    void Clear() noexcept;

    // Pintura e mistura direta no scratchpad
    void PaintDab(Vec2 pos, double radius, Color32 color, double opacity) noexcept;

    // Conta-gotas no scratchpad
    [[nodiscard]] Color32 SampleColor(Vec2 pos) const noexcept;

    [[nodiscard]] const Color32* Pixels() const noexcept { return pixels_.data(); }

private:
    int32_t width_ = 256;
    int32_t height_ = 256;
    std::vector<Color32> pixels_;
};

} // namespace Draw
