#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

struct RasterImageBuffer {
    int32_t width = 0;
    int32_t height = 0;
    std::vector<uint8_t> rgba8888;
    double dpi = 0;   // resolução gravada no arquivo; 0 = a de fábrica do formato
};

using RasterEncodeFn = bool (*)(const std::string& filepath, const RasterImageBuffer& image, int quality);
using RasterDecodeFn = bool (*)(const std::string& filepath, RasterImageBuffer& out_image);

void RegisterRasterImageCodec(RasterEncodeFn encode_fn, RasterDecodeFn decode_fn);

[[nodiscard]] bool EncodeRasterImageFile(
    const std::string& filepath,
    const RasterImageBuffer& image,
    int quality = -1);

[[nodiscard]] bool DecodeRasterImageFile(
    const std::string& filepath,
    RasterImageBuffer& out_image);

} // namespace Draw
