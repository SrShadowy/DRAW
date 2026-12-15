#pragma once

#include "../core/base/types.hpp"
#include <cstddef>

namespace Draw {

// Mesclagem Normal de um trecho de linha: `count` pixels de `src` sobre `dst`, com a opacidade da
// camada, sem máscara, recorte nem cor de camada.
//
// BlendNormalRowReference é a conta de referência, um pixel por vez. BlendNormalRow faz 4 pixels por
// vez onde há SSE2 e usa a referência no resto. As duas dão o mesmo resultado, bit a bit: mesmas
// operações de ponto flutuante, na mesma ordem (test_blend_row_normal).
void BlendNormalRowReference(Color32* dst, const Color32* src, size_t count, float opacity) noexcept;
void BlendNormalRow(Color32* dst, const Color32* src, size_t count, float opacity) noexcept;

} // namespace Draw
