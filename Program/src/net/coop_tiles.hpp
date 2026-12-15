#pragma once

// Tiles no fio do Draw Coop (ficha 16 §5): 256x256 Color32 straight (ADR-001), zlib.

#include "coop_edit_messages.hpp"

#include "../brush/brush_tip.hpp"
#include "../core/layers/layer.hpp"
#include "../core/tiles/tile.hpp"

namespace Draw::Coop {

// Tile nulo ou totalmente transparente -> Empty (sem dados).
void EncodeTilePayload(const Tile* tile, TileEncoding& encoding, Bytes& data);

// false se os dados nao descomprimem EXATAMENTE em um tile (entrada nao confiavel). Em caso de
// falha `out` pode ficar parcialmente escrito: decodifique num tile TEMPORARIO e so entao aplique.
[[nodiscard]] bool DecodeTilePayload(TileEncoding encoding, const Bytes& data, Tile& out);

// Ponta customizada (C2b): hash deterministico e compressao zlib da mascara 8-bit.
[[nodiscard]] uint64_t HashBrushTip(const BrushTip& tip) noexcept;
[[nodiscard]] bool EncodeBrushTip(const BrushTip& tip, CustomTipDataMsg& out);
[[nodiscard]] BrushTipPtr DecodeBrushTip(const CustomTipDataMsg& msg);

// Checksum deterministico (C4): CRC-32 dos tiles ativos nao-vazios da camada.
[[nodiscard]] uint32_t ComputeLayerCrc32(const Layer& layer);

} // namespace Draw::Coop
