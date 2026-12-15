#include "brush_selection_source.hpp"
#include "brush_texture_qt.hpp"
#include "../qt_bridge/brush_tip_qt_adapter.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/layers/layer.hpp"
#include "../../core/selection/selection.hpp"
#include "../../core/tiles/sparse_grid.hpp"

#include <QImage>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// Leitura da camada com o ladrilho em cache: um GetTile por troca de ladrilho, nunca por pixel.
class TilePixelReader {
public:
    explicit TilePixelReader(const SparseGrid& grid) noexcept : grid_(grid) {}

    [[nodiscard]] Color32 At(int32_t x, int32_t y) {
        const int32_t tx = x / Tile::SIZE;
        const int32_t ty = y / Tile::SIZE;
        if (!tile_ || tx != tile_x_ || ty != tile_y_) {
            tile_ = grid_.GetTile(tx, ty);
            tile_x_ = tx;
            tile_y_ = ty;
        }
        if (!tile_) {
            return Color32::Transparent();
        }
        return tile_->Data()[(y % Tile::SIZE) * Tile::SIZE + (x % Tile::SIZE)];
    }

private:
    const SparseGrid& grid_;
    const Tile* tile_ = nullptr;
    int32_t tile_x_ = -1;
    int32_t tile_y_ = -1;
};

int32_t ScaledCoord(int32_t origin, int32_t extent, int index, double scale) noexcept {
    return origin + std::min(extent - 1, static_cast<int32_t>(static_cast<double>(index) * scale));
}

} // namespace

std::shared_ptr<BrushTip> BrushMaskFromSelection(const Canvas& canvas, bool texture) {
    const Layer* layer = canvas.ActiveLayer();
    if (!layer) {
        return nullptr;
    }
    const Selection& selection = canvas.GetSelection();
    RectI bounds(0, 0, canvas.Width(), canvas.Height());
    if (selection.HasSelection()) {
        bounds = selection.Bounds();
    }
    // A seleção pode ter sido arrastada para fora do canvas; corta na área válida (fora = sem tinta).
    bounds.x0 = std::max<int32_t>(0, bounds.x0);
    bounds.y0 = std::max<int32_t>(0, bounds.y0);
    bounds.x1 = std::min<int32_t>(canvas.Width(), bounds.x1);
    bounds.y1 = std::min<int32_t>(canvas.Height(), bounds.y1);
    if (bounds.IsEmpty()) {
        return nullptr;
    }

    const int max_side = texture ? kMaxTextureDimension : kDefaultMaxTipDimension;
    const int32_t width = bounds.Width();
    const int32_t height = bounds.Height();
    const double scale = std::max<double>(1, std::max(width, height) / static_cast<double>(max_side));
    const int out_w = std::max(1, static_cast<int>(std::lround(width / scale)));
    const int out_h = std::max(1, static_cast<int>(std::lround(height / scale)));

    TilePixelReader pixels(layer->Grid());
    QImage image(out_w, out_h, QImage::Format_ARGB32);
    // Fora da seleção: ponta = transparente (sem cobertura); textura = branco (cinza 0, não altera
    // a pintura), para a seleção recortar a textura em vez de virar preto.
    image.fill(texture ? QColor(Qt::white) : QColor(Qt::transparent));
    std::vector<uint8_t> tip_mask;
    if (!texture) {
        tip_mask.resize(static_cast<size_t>(out_w) * static_cast<size_t>(out_h), 0);
    }

    for (int oy = 0; oy < out_h; ++oy) {
        const int32_t sy = ScaledCoord(bounds.y0, height, oy, scale);
        auto* scan = reinterpret_cast<QRgb*>(image.scanLine(oy));
        for (int ox = 0; ox < out_w; ++ox) {
            const int32_t sx = ScaledCoord(bounds.x0, width, ox, scale);
            if (!selection.IsSelected(sx, sy)) {
                continue;
            }
            const Color32 color = pixels.At(sx, sy);
            if (texture) {
                scan[ox] = qRgba(color.r, color.g, color.b, color.a);
            } else {
                tip_mask[static_cast<size_t>(oy) * static_cast<size_t>(out_w) + static_cast<size_t>(ox)] = color.a;
            }
        }
    }

    if (!texture) {
        return BrushTip::FromMask(out_w, out_h, std::move(tip_mask), "Seleção");
    }
    return BrushTipFromQImage(PatternToTextureImage(image, PatternAdjust{}), "Seleção", kMaxTextureDimension);
}

} // namespace Draw
