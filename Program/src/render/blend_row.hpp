#pragma once

#include "renderer.hpp"
#include "blend_modes.hpp"
#include "blend_row_normal.hpp"
#include "blend_row_separable.hpp"
#include "blend_row_source.hpp"
#include <algorithm>

namespace Draw {

// Despacho de mesclagem por modo feito uma vez por trecho de linha (`count` pixels).
// Evita reavaliar o switch dentro de BlendMath::Blend a cada pixel.
inline void BlendRowForMode(const TileRef& ref, Color32* dst, const Color32* src, size_t count) noexcept {
    if (ref.mode == BlendMode::Normal) {
        BlendNormalRow(dst, src, count, ref.opacity);
        return;
    }
    BlendModeRow(ref.mode, dst, src, count, ref.opacity);
}

// Compõe uma linha de camadas sobre o acumulador com suporte a máscaras e recorte. `first` e `count`
// limitam o trecho da linha (padrão: a linha inteira); cada pixel só depende dele mesmo, então compor
// um trecho dá o mesmo resultado que compor a linha toda.
inline void BlendLayerRow(const TileRef& ref, Color32* accum, size_t row_offset,
                          size_t first = 0, size_t count = Tile::SIZE) noexcept {
    row_offset += first;
    const Color32* src = ref.pixels + row_offset;
    Color32* dst = accum + row_offset;

    if (ref.mode == BlendMode::Dissolve) {   // depende da posição do pixel no ladrilho
        BlendLayerRowReference(ref, accum, row_offset - first, first, count);
        return;
    }
    if (!ref.has_layer_color && !ref.mask_pixels && !ref.folder_masks && !ref.clip_pixels) {
        BlendRowForMode(ref, dst, src, count);
        return;
    }

    // Opacidade de camada vai de 0 a 1. Acima disso a linha do Normal copia a origem opaca, o que
    // a conta pixel a pixel deste caminho nunca fez: vale a referência.
    if (ref.opacity > BlendMath::kUnitF) {
        BlendLayerRowReference(ref, accum, row_offset - first, first, count);
        return;
    }
    // Cor de camada, máscara e recorte entram na linha de origem; a mesclagem é a mesma das outras.
    Color32 prepared[Tile::SIZE];
    const size_t safe_count = std::min<size_t>(count, Tile::SIZE);
    PrepareLayerRow(ref, row_offset, safe_count, prepared);
    BlendRowForMode(ref, dst, prepared, safe_count);
}

} // namespace Draw
