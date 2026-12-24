#pragma once

#include "../core/layers/layer.hpp"
#include "../core/base/types.hpp"
#include <cstddef>

namespace Draw {

// Modos que trocam a cor da origem (Cor, Matiz, Saturação, Luminância, Cor mais escura/clara e Limiar
// 1-bit) em linha: calcula a cor nova da origem 4 pixels por vez e mescla como o
// Normal. Mesmo resultado, bit a bit, de BlendMath::Blend pixel a pixel (test_blend_row_modes).
// HasRecolorRow diz se o build tem essa versão (e para quais modos); sem ela, BlendRecolorRow não
// deve ser chamada.
[[nodiscard]] bool HasRecolorRow(BlendMode mode) noexcept;
void BlendRecolorRow(BlendMode mode, Color32* dst, const Color32* src, size_t count, float opacity) noexcept;

} // namespace Draw
