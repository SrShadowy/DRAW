#include "image_exporter.hpp"
#include "../render/renderer.hpp"

#include <algorithm>
#include <cstdint>

namespace Draw {

namespace {

constexpr int kRgbaChannels = 4;

} // namespace

RasterImageBuffer ImageExporter::RenderToRgba(const Canvas& canvas, bool flatten_paper) {
    const int32_t w = std::max(1, canvas.Width());
    const int32_t h = std::max(1, canvas.Height());
    const size_t pixel_count = static_cast<size_t>(w) * static_cast<size_t>(h);

    RasterImageBuffer out;
    out.width = w;
    out.height = h;
    out.rgba8888.assign(pixel_count * kRgbaChannels, 0);

    if (flatten_paper) {
        const Color32 paper = canvas.PaperColor();
        for (size_t i = 0; i < pixel_count; ++i) {
            const size_t idx = i * kRgbaChannels;
            out.rgba8888[idx + 0] = paper.r;
            out.rgba8888[idx + 1] = paper.g;
            out.rgba8888[idx + 2] = paper.b;
            out.rgba8888[idx + 3] = paper.a;
        }
    }

    TileSurface surface;
    surface.data = out.rgba8888.data();
    surface.bytes_per_line = w * kRgbaChannels;
    surface.width = w;
    surface.height = h;
    surface.premultiplied = false;

    Renderer renderer;
    renderer.CompositeRect(canvas, surface, RectI(0, 0, w, h));
    return out;
}

Status ImageExporter::Export(const std::string& filepath, const Canvas& canvas, bool flatten_paper, int quality) {
    const RasterImageBuffer buffer = RenderToRgba(canvas, flatten_paper);
    return EncodeRasterImageFile(filepath, buffer, quality) ? Status::Success : Status::IOError;
}

} // namespace Draw
