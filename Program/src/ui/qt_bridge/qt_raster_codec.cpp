#include "qt_raster_codec.hpp"
#include "../../io/raster_image_codec.hpp"

#include <QImage>
#include <QString>
//#include <algorithm>
#include <cstring>

namespace Draw {

namespace {

constexpr int kDefaultJpegQuality = 95;
constexpr int kRgbaStrideFactor = 4;

bool QtEncodeRasterImage(
    const std::string& filepath,
    const RasterImageBuffer& image,
    int quality
) {
    if (image.width <= 0 || image.height <= 0) {
        return false;
    }
    const size_t min_bytes = static_cast<size_t>(image.width) * static_cast<size_t>(image.height) * kRgbaStrideFactor;
    if (image.rgba8888.size() < min_bytes) {
        return false;
    }

    const QImage target(
        image.rgba8888.data(),
        image.width,
        image.height,
        image.width * kRgbaStrideFactor,
        QImage::Format_RGBA8888);

    const QString qpath = QString::fromStdString(filepath);
    const bool is_jpeg = qpath.endsWith(".jpg", Qt::CaseInsensitive)
        || qpath.endsWith(".jpeg", Qt::CaseInsensitive);
    if (is_jpeg) {
        const QImage rgb_img = target.convertToFormat(QImage::Format_RGB888);
        return rgb_img.save(qpath, "JPEG", quality > 0 ? quality : kDefaultJpegQuality);
    }

    return target.save(qpath, nullptr, quality);
}

bool QtDecodeRasterImage(
    const std::string& filepath,
    RasterImageBuffer& out_image
) {
    const QImage img(QString::fromStdString(filepath));
    if (img.isNull()) {
        return false;
    }
    const QImage conv = img.convertToFormat(QImage::Format_RGBA8888);
    const int32_t w = conv.width();
    const int32_t h = conv.height();
    const size_t row_bytes = static_cast<size_t>(w) * kRgbaStrideFactor;

    out_image.width = w;
    out_image.height = h;
    out_image.rgba8888.resize(row_bytes * static_cast<size_t>(h));

    for (int32_t y = 0; y < h; ++y) {
        std::memcpy(
            out_image.rgba8888.data() + static_cast<size_t>(y) * row_bytes,
            conv.constScanLine(y),
            row_bytes);
    }
    return true;
}

} // namespace

void RegisterQtRasterCodec() {
    RegisterRasterImageCodec(&QtEncodeRasterImage, &QtDecodeRasterImage);
}

} // namespace Draw
