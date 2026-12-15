#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/selection/selection.hpp"
#include "../io/user_settings_bucket_io.hpp"
#include "bucket_fill_mask.hpp"
#include "bucket_source.hpp"
#include <cstdint>
#include <cstdlib>
#include <optional>

namespace Draw {

// F23 — detecção do balde e da varinha (uso interno de tools/). Limites inclusivos.
struct FillBounds {
    int32_t min_x = 0;
    int32_t max_x = 0;
    int32_t min_y = 0;
    int32_t max_y = 0;
    int32_t width = 0;
};

// Métrica de tolerância do balde e da varinha: diferença média por canal (RGBA, inteira) ≤ tolerância.
[[nodiscard]] inline bool WithinTolerance(Color32 c, Color32 target, int tolerance) noexcept {
    const int diff = (std::abs(c.r - target.r) +
                      std::abs(c.g - target.g) +
                      std::abs(c.b - target.b) +
                      std::abs(c.a - target.a)) / 4;
    return diff <= tolerance;
}

// Área onde o balde pode agir: o canvas, ou o retângulo da seleção.
[[nodiscard]] FillBounds ComputeFillBounds(const Canvas& canvas, const Selection& sel) noexcept;

// A região conectada parecida com (start_x, start_y), lida em `source`, dentro de `bounds` e da
// seleção, com tolerância e fechar vãos (F23d). nullopt = não há o que pintar (mesma cor de
// `fill_color` na própria camada e nada a crescer; sem `fill_color`, nunca).
[[nodiscard]] std::optional<FillMask> DetectConnected(BucketDetectionSource& source, const Selection& sel,
                                                      const FillBounds& bounds, const BucketSettings& opts,
                                                      int32_t start_x, int32_t start_y,
                                                      std::optional<Color32> fill_color);

} // namespace Draw
