#pragma once

#include "../core/layers/layer.hpp"
#include "../core/base/types.hpp"
#include <cstddef>

namespace Draw {

// Mesclagem de um trecho de linha nos modos que não são o Normal: `count` pixels de `src` sobre
// `dst`, com a opacidade da camada, sem máscara, recorte nem cor de camada.
//
// BlendModeRowReference é a conta de referência: BlendMath::Blend pixel a pixel. BlendModeRow faz 4
// pixels por vez (SSE2) nos modos em que cada canal sai de uma conta só dos dois canais
// (Multiplicar, Tela, Sobrepor, Luz Direta, Luz Suave, Brilho, Sombra, Escurecer, Clarear, Diferença,
// Subexposição e Superexposição de Cor, e os de blend_row_contrast.cpp). Cor, Matiz, Saturação,
// Luminância, Cor mais escura/clara e Limiar 1-bit trocam a cor da origem e mesclam como o
// Normal (blend_row_recolor). Sem SSE2 vale a referência em todos. As duas dão o mesmo resultado, bit a bit (test_blend_row_modes).
void BlendModeRowReference(BlendMode mode, Color32* dst, const Color32* src, size_t count,
                           float opacity) noexcept;
void BlendModeRow(BlendMode mode, Color32* dst, const Color32* src, size_t count, float opacity) noexcept;

// O modo tem a versão de 4 pixels por vez neste build?
[[nodiscard]] bool HasFastModeRow(BlendMode mode) noexcept;

} // namespace Draw
