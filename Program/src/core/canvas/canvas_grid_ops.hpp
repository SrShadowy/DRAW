#pragma once

#include "../layers/layer.hpp"
#include "canvas.hpp"

namespace Draw {

// Reamostra uma grade para [off_x, off_x + new_w) x [off_y, off_y + new_h): o pixel (x, y) da
// origem vira (x - off_x, y - off_y). Pixels fora do novo retângulo e transparentes não são
// copiados. Serve para grid, máscara e umidade (os três usam alfa para conteúdo).
[[nodiscard]] SparseGrid CropGridToCanvas(const SparseGrid& grid,
                                         int32_t off_x,
                                         int32_t off_y,
                                         int32_t new_w,
                                         int32_t new_h);
// F51: a grade girada/espelhada dentro de uma folha `width`×`height` (as dimensões de ANTES; no giro
// de 90° a folha nova tem largura e altura trocadas). Pixel fora da folha ou transparente não vem.
[[nodiscard]] SparseGrid ReorientGrid(const SparseGrid& grid, CanvasOrientation op,
                                      int32_t width, int32_t height);

// F51: onde o retângulo de pixels `rect` vai parar (mesma folha `width`×`height` de antes).
[[nodiscard]] RectI ReorientRect(const RectI& rect, CanvasOrientation op, int32_t width, int32_t height) noexcept;

// F25: a máscara acompanha a folha (mesma convenção de CropGridToCanvas).
void CropLayerMask(Layer& layer, int32_t off_x, int32_t off_y, int32_t new_w, int32_t new_h);

void CropSingleLayerGrid(Layer& layer,
                         int32_t off_x,
                         int32_t off_y,
                         int32_t new_w,
                         int32_t new_h);

// Alfa que sobra de um pixel quando a máscara esconde `hidden` dele.
[[nodiscard]] inline uint8_t MaskedAlpha(uint8_t alpha, uint8_t hidden) noexcept {
    constexpr uint32_t kFullAlpha = 255;
    return static_cast<uint8_t>(alpha * (kFullAlpha - hidden) / kFullAlpha);
}
// F25: apaga de `color` o que `mask` esconde (alfa do pixel × o que a máscara deixa à mostra).
void BakeMaskTile(Tile& color, const Tile& mask) noexcept;
// F25: grava a máscara inteira nos pixels da camada e a remove. Sem máscara, não faz nada.
void BakeLayerMask(Layer& layer);

// Grava nos pixels o que a cor e a opacidade da camada mostram: ela fica sem cor e em 100%.
void BakeLayerLook(Layer& layer);
// `layer` tem cor ou opacidade para BakeLayerLook gravar?
[[nodiscard]] bool HasLookToBake(const Layer& layer) noexcept;

void BlendLayerTileDown(const Layer& src_layer,
                        Layer& dst_layer,
                        int32_t canvas_w,
                        int32_t canvas_h,
                        int32_t tx,
                        int32_t ty,
                        const Tile& src_tile);

} // namespace Draw
