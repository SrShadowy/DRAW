#pragma once

#include "layer.hpp"

namespace Draw {

// Reamostra uma grade para [off_x, off_x + new_w) x [off_y, off_y + new_h): o pixel (x, y) da
// origem vira (x - off_x, y - off_y). Pixels fora do novo retângulo e transparentes não são
// copiados. Serve para grid, máscara e umidade (os três usam alfa para conteúdo).
[[nodiscard]] SparseGrid CropGridToCanvas(const SparseGrid& grid,
                                         int32_t off_x,
                                         int32_t off_y,
                                         int32_t new_w,
                                         int32_t new_h);

// Reamostra e recorta os ladrilhos da grade de uma camada para [off_x, off_x + new_w) x [off_y, off_y + new_h).
void CropSingleLayerGrid(Layer& layer,
                         int32_t off_x,
                         int32_t off_y,
                         int32_t new_w,
                         int32_t new_h);

// F25: apaga de `color` o que `mask` esconde (alfa do pixel × o que a máscara deixa à mostra).
void BakeMaskTile(Tile& color, const Tile& mask) noexcept;
// F25: grava a máscara inteira nos pixels da camada e a remove. Sem máscara, não faz nada.
void BakeLayerMask(Layer& layer);

// Mescla os pixels não transparentes de um ladrilho da camada superior na camada inferior.
void BlendLayerTileDown(const Layer& src_layer,
                        Layer& dst_layer,
                        int32_t canvas_w,
                        int32_t canvas_h,
                        int32_t tx,
                        int32_t ty,
                        const Tile& src_tile);

} // namespace Draw
