#pragma once

#include "../../core/base/types.hpp"
#include "../../core/effects/gradient_ramp.hpp"
#include "../../tools/gradient_tool.hpp"

namespace Draw {

// F55 — ferramenta Gradiente no canvas: o arraste em andamento e o que o painel escolheu.
struct CanvasGradientState {
    Vec2 start{0, 0};
    Vec2 end{0, 0};
    bool is_dragging = false;
    GradientPreset preset = FactoryGradients().front();
    GradientType type = GradientType::Linear;
};

} // namespace Draw
