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

// Pixels de um ladrilho num commit (protocolo 9). Com `previous` (o conteúdo de antes, que todos os
// participantes têm) vai só a diferença, quando ela compensa; sem ele, ou se mudou mais da metade
// do ladrilho, vai o ladrilho inteiro. Preenche `encoding`, `data` e `content_crc`.
void EncodeCommitPixels(const Tile* tile, const Tile* previous, CommitTileMsg& msg);
// A menor das duas formas, comparadas depois de compactar: para edições que mudam ladrilhos de qualquer jeito
// (balde, mover, filtros, desfazer). A diferença nem sempre ganha: mover a camada inteira pesa menos inteiro.
void EncodeSmallestPixels(const Tile* tile, const Tile* previous, TileEncoding& encoding, Bytes& data,
                          uint32_t& content_crc);
// Cada ladrilho comprime sozinho, em vários núcleos; poucos comprimem antes de as threads acordarem.
inline constexpr int kParallelEncodeMinTiles = 4;
[[nodiscard]] int EncodeThreads();
// `diff` (já descomprimido) vira o conteúdo novo: XOR com `base` (nullptr = ladrilho vazio).
void ApplyTileDiff(Tile& diff, const Tile* base) noexcept;
[[nodiscard]] uint32_t TileCrc32(const Tile& tile) noexcept;

// Ponta customizada (C2b): hash deterministico e compressao zlib da mascara 8-bit.
[[nodiscard]] uint64_t HashBrushTip(const BrushTip& tip) noexcept;
[[nodiscard]] bool EncodeBrushTip(const BrushTip& tip, CustomTipDataMsg& out);
[[nodiscard]] BrushTipPtr DecodeBrushTip(const CustomTipDataMsg& msg);

// Checksum deterministico (C4): CRC-32 dos tiles ativos nao-vazios da camada.
[[nodiscard]] uint32_t ComputeLayerCrc32(const Layer& layer);
// O mesmo para um plano; no da máscara entra também se ela existe e está ligada (coop_plane.hpp).
[[nodiscard]] uint32_t ComputePlaneCrc32(const Layer& layer, int32_t plane);

} // namespace Draw::Coop
