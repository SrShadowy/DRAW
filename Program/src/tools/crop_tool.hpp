#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/base/types.hpp"

namespace Draw {

class CropTool {
public:
    CropTool() = default;
    ~CropTool() = default;

    void BeginDrag(Vec2 start_pt) noexcept;
    void UpdateDrag(Vec2 current_pt) noexcept;
    void EndDrag() noexcept;

    [[nodiscard]] bool IsDragging() const noexcept { return is_dragging_; }
    [[nodiscard]] bool HasSelection() const noexcept { return has_selection_; }
    [[nodiscard]] RectI SelectionRect() const noexcept;
    void Clear() noexcept;

    // Executa o corte físico no canvas e redefine dimensões
    Status ExecuteCrop(Canvas& canvas);

private:
    bool is_dragging_ = false;
    bool has_selection_ = false;
    Vec2 start_pos_;
    Vec2 end_pos_;
};

} // namespace Draw
