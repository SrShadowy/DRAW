#pragma once

#include "big_endian_cursor.hpp"
#include "psd_format.hpp"
#include <cstdint>
#include <vector>

namespace Draw {

inline constexpr uint16_t kPsdCompressionRaw = 0;
inline constexpr uint16_t kPsdCompressionRle = 1;
inline constexpr uint16_t kPsdCompressionZip = 2;
inline constexpr uint16_t kPsdCompressionZipPredict = 3;

inline constexpr uint16_t kPsdDepth1 = 1;
inline constexpr uint16_t kPsdDepth8 = 8;
inline constexpr uint16_t kPsdDepth16 = 16;

inline constexpr uint16_t kPsdModeBitmap = 0;
inline constexpr uint16_t kPsdModeGrayscale = 1;
inline constexpr uint16_t kPsdModeIndexed = 2;
inline constexpr uint16_t kPsdModeRgb = 3;
inline constexpr uint16_t kPsdModeCmyk = 4;

// Decodifica uma linha PackBits (Apple/PSD RLE) para `out_row` de tamanho `expected_bytes`.
bool DecodePackBitsRow(BigEndianCursor& cursor, uint8_t* out_row, size_t expected_bytes) noexcept;

// Decodifica um único canal de camada (com cabeçalho de compressão de 2 bytes) para 8 bits/amostra.
bool DecodePsdLayerChannel(BigEndianCursor& cursor,
                           int32_t width,
                           int32_t height,
                           uint16_t depth,
                           std::vector<uint8_t>& out_8bit,
                           PsdVariant variant = PsdVariant::Psd);

// Canais da imagem achatada que o DRAW usa: até quatro de cor, ou três de cor e o alfa.
inline constexpr uint16_t kPsdMergedChannelsUsed = 4;

// Decodifica os canais da imagem achatada (Merged Image Data) para 8 bits/amostra por canal. Só os
// kPsdMergedChannelsUsed primeiros saem em `out_channels`.
bool DecodePsdMergedChannels(BigEndianCursor& cursor,
                             int32_t width,
                             int32_t height,
                             uint16_t channels,
                             uint16_t depth,
                             std::vector<std::vector<uint8_t>>& out_channels,
                             PsdVariant variant = PsdVariant::Psd);

} // namespace Draw
