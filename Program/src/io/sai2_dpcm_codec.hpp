#pragma once

#include "../core/base/types.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Draw::Sai2Codec {

constexpr int32_t kSaiSubTileSize = 32;
constexpr int kSaiSubTilePixelCount = 1024;
constexpr int kSaiChannelCount = 4;
constexpr int kSai14BitMax = 16384;
constexpr int kSai14BitHalf = 8192;

constexpr uint8_t kLpixRowMarker = 0x8D;
constexpr uint8_t kLpixOpMask = 0xF0;
constexpr uint8_t kLpixOpSkipEmpty = 0x00;
constexpr uint8_t kLpixOpSolidTile = 0x50;
constexpr uint8_t kLpixOpCompressedTile = 0xA0;
constexpr uint8_t kLpixOpRowEnd = 0xF0;

constexpr uint32_t kSaiVisibleFlagHigh = 0x00010000u;
constexpr uint32_t kSaiVisibleFlagLow = 0x01u;

/// Codifica bloco 32x32 em fluxo DPCM 14-bit premultiplied + Exp-Golomb por canal.
[[nodiscard]] std::vector<uint8_t> EncodeTileDPCM(
    const Color32 pixels[kSaiSubTileSize][kSaiSubTileSize]
);

/// Decodifica fluxo Exp-Golomb de deltas 14-bit para os 4 canais BGRA de um bloco 32x32.
[[nodiscard]] bool DecodeTileExpGolomb(
    const uint8_t* cdata,
    size_t clen,
    int16_t deltas[kSaiChannelCount][kSaiSubTilePixelCount]
);

/// Reconstroi pixels Color32 straight-alpha a partir de deltas DPCM 14-bit premultiplied.
void ReconstructTile(
    const int16_t deltas[kSaiChannelCount][kSaiSubTilePixelCount],
    Color32 out_px[kSaiSubTileSize][kSaiSubTileSize]
);

/// Converte componente alfa 14-bit e BGR premultiplied 14-bit para Color32 straight.
[[nodiscard]] Color32 Unpremultiply14BitToColor32(int b14, int g14, int r14, int a14) noexcept;

} // namespace Draw::Sai2Codec
