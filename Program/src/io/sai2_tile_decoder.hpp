#pragma once

#include "sai2_dpcm_codec.hpp"
#include "../core/layers/layer.hpp"
#include "../core/base/types.hpp"
#include <cstddef>
#include <cstdint>
#include <string>

namespace Draw::Sai2Codec {

/// Converte cadeia UTF-16LE (sub-bloco NAME do SAI2) para UTF-8.
[[nodiscard]] std::string Utf16ToUtf8(const char16_t* u16, size_t len);

/// Decodifica uma linha completa de sub-tiles 32x32 de um chunk LPIX gravando na camada.
void DecodeLpixRow(
    const uint8_t* rdata,
    size_t rsz,
    int32_t start_tile_x,
    int32_t tile_y,
    int32_t canvas_w,
    int32_t canvas_h,
    Layer& layer
);

} // namespace Draw::Sai2Codec
