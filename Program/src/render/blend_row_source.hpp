#pragma once

#include "renderer.hpp"
#include <cstddef>

namespace Draw {

// Trecho de linha de uma camada já com a cor de camada, a máscara e o recorte aplicados, pronto
// para BlendRowForMode. `row_offset` é o primeiro pixel do trecho dentro do ladrilho; `out` recebe
// `count` pixels (no máximo Tile::SIZE). Pixel que fica sem cobertura sai com alfa 0, e a mesclagem
// o pula. As contas são as mesmas de antes, pixel a pixel, só que feitas antes da mesclagem: assim a
// camada com recorte ou máscara usa a mesma mesclagem rápida das outras.
//
// PrepareLayerRowReference é a conta de referência, um pixel por vez. PrepareLayerRow faz o alfa de
// 4 pixels por vez onde há SSE2; as duas dão os mesmos bytes (test_blend_row_modes).
void PrepareLayerRowReference(const TileRef& ref, size_t row_offset, size_t count, Color32* out) noexcept;
void PrepareLayerRow(const TileRef& ref, size_t row_offset, size_t count, Color32* out) noexcept;

// A composição de uma linha com cor de camada, máscara ou recorte como era antes de existir a linha
// preparada: decide e mescla pixel a pixel. Fica como especificação para os testes.
void BlendLayerRowReference(const TileRef& ref, Color32* accum, size_t row_offset, size_t first,
                            size_t count) noexcept;

} // namespace Draw
