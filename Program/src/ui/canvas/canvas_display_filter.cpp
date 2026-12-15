#include "canvas_display_filter.hpp"

#include "../../core/layers/layer.hpp"
#include <QRgb>

namespace Draw {

Color32 DesaturateColor(Color32 color) noexcept {
    return ApplyLayerColor(color, Color32::Black(), Color32::White());
}

QImage DesaturateImage(const QImage& source) {
    // Os ladrilhos do cache sao premultiplied; converter para straight antes de
    // trocar RGB preserva a transparencia e devolve o formato original ao final.
    // Lê e escreve a linha direto (QRgb): pixelColor/setPixelColor custavam caro a cada repintura.
    QImage out = source.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < out.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < out.width(); ++x) {
            const QRgb px = row[x];
            const Color32 c(static_cast<uint8_t>(qRed(px)), static_cast<uint8_t>(qGreen(px)),
                            static_cast<uint8_t>(qBlue(px)), static_cast<uint8_t>(qAlpha(px)));
            const Color32 gray = DesaturateColor(c);
            row[x] = qRgba(gray.r, gray.g, gray.b, gray.a);
        }
    }
    return out.convertToFormat(source.format());
}

} // namespace Draw
