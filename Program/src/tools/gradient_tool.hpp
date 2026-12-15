#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/base/types.hpp"
#include <unordered_map>
#include <cstdint>

namespace Draw {

enum class GradientType : uint8_t {
    Linear = 0,
    Radial
};

class GradientTool {
public:
    static RectI Apply(Canvas& canvas, Vec2 start, Vec2 end, 
                       Color32 start_color, Color32 end_color, 
                       GradientType type = GradientType::Linear,
                       std::unordered_map<uint64_t, TilePtr>* out_old_tiles = nullptr);
};

} // namespace Draw
