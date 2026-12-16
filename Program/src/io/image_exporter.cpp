#include "image_exporter.hpp"
#include "../render/renderer.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace Draw {

namespace {

constexpr int kRgbaChannels = 4;
constexpr int kAlphaChannel = 3;
constexpr uint32_t kOpaque = 255;
constexpr uint32_t kHalfOpaque = kOpaque / 2;

// Cada pixel (alfa reto) por cima do papel: "source over" com o papel embaixo.
void PutPaperUnder(std::vector<uint8_t>& rgba, Color32 paper) {
    const uint8_t paper_rgb[] = {paper.r, paper.g, paper.b};
    const uint32_t paper_a = paper.a;
    for (size_t idx = 0; idx < rgba.size(); idx += kRgbaChannels) {
        const uint32_t a = rgba[idx + kAlphaChannel];
        if (a == kOpaque) {
            continue;
        }
        // Peso do papel = alfa do papel × o que a imagem deixa passar.
        const uint32_t under = (paper_a * (kOpaque - a) + kHalfOpaque) / kOpaque;
        const uint32_t out_a = a + under;
        for (int c = 0; c < kAlphaChannel; ++c) {
            const uint32_t sum = rgba[idx + c] * a + paper_rgb[c] * under;
            rgba[idx + c] = static_cast<uint8_t>(out_a == 0 ? 0 : (sum + out_a / 2) / out_a);
        }
        rgba[idx + kAlphaChannel] = static_cast<uint8_t>(out_a);
    }
}

} // namespace

RasterImageBuffer ImageExporter::RenderToRgba(const Canvas& canvas, bool flatten_paper) {
    const int32_t w = std::max(1, canvas.Width());
    const int32_t h = std::max(1, canvas.Height());
    const size_t pixel_count = static_cast<size_t>(w) * static_cast<size_t>(h);

    RasterImageBuffer out;
    out.width = w;
    out.height = h;
    out.rgba8888.assign(pixel_count * kRgbaChannels, 0);

    TileSurface surface;
    surface.data = out.rgba8888.data();
    surface.bytes_per_line = w * kRgbaChannels;
    surface.width = w;
    surface.height = h;
    surface.premultiplied = false;

    Renderer renderer;
    renderer.CompositeRect(canvas, surface, RectI(0, 0, w, h));
    // O compositor grava a imagem por cima de tudo (não mistura com o que já estava na superfície):
    // o papel entra depois, por baixo da imagem composta.
    if (flatten_paper) {
        PutPaperUnder(out.rgba8888, canvas.PaperColor());
    }
    return out;
}

Status ImageExporter::Export(const std::string& filepath, const Canvas& canvas, bool flatten_paper, int quality) {
    const RasterImageBuffer buffer = RenderToRgba(canvas, flatten_paper);
    return EncodeRasterImageFile(filepath, buffer, quality) ? Status::Success : Status::IOError;
}

} // namespace Draw
