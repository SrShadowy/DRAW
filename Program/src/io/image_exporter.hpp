#pragma once

#include "../core/base/types.hpp"
#include "../core/canvas/canvas.hpp"
#include "raster_image_codec.hpp"
#include <string>

namespace Draw {

// Exportador rápido de imagens rasterizadas (PNG, JPEG, BMP, PPM).
class ImageExporter {
public:
    [[nodiscard]] static RasterImageBuffer RenderToRgba(const Canvas& canvas, bool flatten_paper = true);
    static Status Export(const std::string& filepath, const Canvas& canvas, bool flatten_paper = true, int quality = -1);
};

} // namespace Draw
