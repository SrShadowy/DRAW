#include "brush_mask_png.hpp"

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <vector>

namespace Draw {

namespace {
constexpr int kChannelMax = 255;
}

bool WriteMaskPng(const BrushTip& tip, const QString& path) {
    if (tip.Width() <= 0 || tip.Height() <= 0) {
        return false;
    }
    QImage image(tip.Width(), tip.Height(), QImage::Format_Grayscale8);
    const std::vector<uint8_t>& mask = tip.Mask();
    for (int y = 0; y < tip.Height(); ++y) {
        uchar* row = image.scanLine(y);
        for (int x = 0; x < tip.Width(); ++x) {
            row[x] = static_cast<uchar>(kChannelMax - mask[static_cast<size_t>(y) * tip.Width() + x]);
        }
    }
    return QDir().mkpath(QFileInfo(path).absolutePath()) && image.save(path, "PNG");
}

} // namespace Draw
