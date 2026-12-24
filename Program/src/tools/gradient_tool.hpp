#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/base/types.hpp"
#include "../core/effects/gradient_ramp.hpp"
#include <unordered_map>
#include <cstdint>

namespace Draw {

enum class GradientType : uint8_t {
    Linear = 0,
    Radial
};

class GradientTool {
public:
    // Sem parada translúcida, o degradê troca o que havia na área (como sempre foi). Com alguma, entra por
    // cima da pintura, na medida da opacidade de cada ponto. `ramp` já em ordem, com duas paradas ou mais.
    static RectI Apply(Canvas& canvas, Vec2 start, Vec2 end, GradientRamp ramp,
                       GradientType type = GradientType::Linear,
                       std::unordered_map<uint64_t, TilePtr>* out_old_tiles = nullptr);
    // Duas cores, de ponta a ponta.
    static RectI Apply(Canvas& canvas, Vec2 start, Vec2 end, 
                       Color32 start_color, Color32 end_color, 
                       GradientType type = GradientType::Linear,
                       std::unordered_map<uint64_t, TilePtr>* out_old_tiles = nullptr);
};

} // namespace Draw
