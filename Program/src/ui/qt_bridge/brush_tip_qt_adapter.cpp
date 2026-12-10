#include "brush_tip_qt_adapter.hpp"

#include <QFileInfo>
#include <cstring>

namespace Draw {

QImage BrushTipToQImage(const BrushTip& tip) {
    const int w = tip.Width();
    const int h = tip.Height();
    if (w <= 0 || h <= 0) {
        return QImage();
    }

    const std::vector<uint8_t>& mask = tip.Mask();
    if (mask.size() < static_cast<size_t>(w) * static_cast<size_t>(h)) {
        return QImage();
    }

    QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < h; ++y) {
        auto* scan = reinterpret_cast<QRgb*>(img.scanLine(y));
        const size_t row = static_cast<size_t>(y) * static_cast<size_t>(w);
        for (int x = 0; x < w; ++x) {
            scan[x] = qRgba(0, 0, 0, mask[row + static_cast<size_t>(x)]);
        }
    }
    return img;
}

std::shared_ptr<BrushTip> BrushTipFromQImage(const QImage& image, const std::string& name, int max_dimension) {
    if (image.isNull()) {
        return nullptr;
    }

    QImage conv = image;
    if (conv.width() > max_dimension || conv.height() > max_dimension) {
        conv = conv.scaled(max_dimension, max_dimension, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    conv = conv.convertToFormat(QImage::Format_RGBA8888);
    if (conv.isNull()) {
        return nullptr;
    }

    if (conv.bytesPerLine() == conv.width() * 4) {
        return BrushTip::FromRgba8(conv.constBits(), conv.width(), conv.height(), name, max_dimension);
    }

    std::vector<uint8_t> packed(static_cast<size_t>(conv.width()) * static_cast<size_t>(conv.height()) * 4u);
    const size_t row_bytes = static_cast<size_t>(conv.width()) * 4u;
    for (int y = 0; y < conv.height(); ++y) {
        std::memcpy(packed.data() + static_cast<size_t>(y) * row_bytes, conv.constScanLine(y), row_bytes);
    }
    return BrushTip::FromRgba8(packed.data(), conv.width(), conv.height(), name, max_dimension);
}

std::shared_ptr<BrushTip> BrushTipFromImageFile(const std::string& file_path, int max_dimension) {
    const QString qpath = QString::fromStdString(file_path);
    const QImage img(qpath);
    if (img.isNull()) {
        return nullptr;
    }
    const std::string name = QFileInfo(qpath).baseName().toStdString();
    return BrushTipFromQImage(img, name, max_dimension);
}

} // namespace Draw
