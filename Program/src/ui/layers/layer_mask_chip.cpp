// LayerMaskActions — a miniatura da máscara na linha da camada.

#include "layer_mask_actions.hpp"
#include <QPainter>
#include <QPixmap>
#include <algorithm>
#include <vector>

namespace Draw {

namespace {

constexpr int kSamplesPerPx = 4;   // amostras por px de tela em cada eixo: um traço fino não some
constexpr int kMaxHide = 255;
constexpr QRgb kFrame = 0xFF6B7280;
constexpr QRgb kFrameTarget = 0xFF38BDF8;
constexpr QRgb kInactive = 0xFFEF4444;
constexpr double kFramePen = 1.0;
constexpr double kFrameTargetPen = 2.0;
constexpr double kInactivePen = 2.0;

// Primeira amostra cujo ponto na folha é >= `position`.
int FirstSample(int64_t position, int samples, int32_t length) {
    return static_cast<int>(std::clamp<int64_t>((position * samples + length - 1) / length, 0, samples));
}

// A máscara reduzida a `size` px, em cinza. Percorre os ladrilhos que existem: o resto é branco.
QImage ReducedMask(const Canvas& canvas, const Layer& layer, QSize size) {
    const int columns = size.width() * kSamplesPerPx;
    const int rows = size.height() * kSamplesPerPx;
    std::vector<int> hidden(static_cast<size_t>(size.width()) * size.height(), 0);
    for (const auto& [key, tile] : layer.MaskGrid().Tiles()) {
        const int32_t left = SparseGrid::KeyToTileX(key) * Tile::SIZE;
        const int32_t top = SparseGrid::KeyToTileY(key) * Tile::SIZE;
        if (!tile || left < 0 || top < 0) {
            continue;
        }
        const int col_end = FirstSample(left + Tile::SIZE, columns, canvas.Width());
        const int row_end = FirstSample(top + Tile::SIZE, rows, canvas.Height());
        for (int row = FirstSample(top, rows, canvas.Height()); row < row_end; ++row) {
            const int64_t y = static_cast<int64_t>(row) * canvas.Height() / rows - top;
            const Color32* line = tile->Data() + static_cast<size_t>(std::clamp<int64_t>(y, 0, Tile::SIZE - 1)) * Tile::SIZE;
            int* out = hidden.data() + static_cast<size_t>(row / kSamplesPerPx) * size.width();
            for (int col = FirstSample(left, columns, canvas.Width()); col < col_end; ++col) {
                const int64_t x = static_cast<int64_t>(col) * canvas.Width() / columns - left;
                out[col / kSamplesPerPx] += line[std::clamp<int64_t>(x, 0, Tile::SIZE - 1)].a;
            }
        }
    }
    QImage image(size, QImage::Format_Grayscale8);
    for (int y = 0; y < size.height(); ++y) {
        uchar* line = image.scanLine(y);
        for (int x = 0; x < size.width(); ++x) {
            const int sum = hidden[static_cast<size_t>(y) * size.width() + x];
            line[x] = static_cast<uchar>(kMaxHide - sum / (kSamplesPerPx * kSamplesPerPx));
        }
    }
    return image;
}

} // namespace

QIcon LayerMaskActions::ChipIcon(const Canvas& canvas, const Layer& layer, int size_px) {
    QPixmap pixmap(size_px, size_px);
    pixmap.fill(Qt::transparent);
    if (canvas.Width() <= 0 || canvas.Height() <= 0) {
        return QIcon(pixmap);
    }
    const int margin = static_cast<int>(kFrameTargetPen);
    const int inner = std::max(1, size_px - margin * 2);
    const QSize size = QSize(canvas.Width(), canvas.Height())
                           .scaled(inner, inner, Qt::KeepAspectRatio)
                           .expandedTo(QSize(1, 1));
    const QRect box(QPoint((size_px - size.width()) / 2, (size_px - size.height()) / 2), size);
    QPainter painter(&pixmap);
    painter.drawImage(box.topLeft(), ReducedMask(canvas, layer, size));
    painter.setRenderHint(QPainter::Antialiasing, true);
    const double pen = layer.PaintsOnMask() ? kFrameTargetPen : kFramePen;
    painter.setPen(QPen(QColor(layer.PaintsOnMask() ? kFrameTarget : kFrame), pen));
    painter.drawRect(QRectF(box).adjusted(-pen / 2, -pen / 2, pen / 2, pen / 2));
    if (!layer.IsMaskActive()) {
        painter.setPen(QPen(QColor(kInactive), kInactivePen));
        painter.drawLine(box.topLeft(), box.bottomRight());
        painter.drawLine(box.topRight(), box.bottomLeft());
    }
    return QIcon(pixmap);
}

} // namespace Draw
