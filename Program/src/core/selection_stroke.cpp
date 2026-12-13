#include "selection_stroke.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr Color32 kSelectedMaskPixel(255, 255, 255, 255);

// Coordenada do centro do pixel `index`, sem perder precisão em canvas grande.
[[nodiscard]] double PixelCenter(int32_t index) noexcept {
    return static_cast<double>(2 * static_cast<int64_t>(index) + 1) / 2;
}

// Quadrado da distância de (px, py) ao segmento a–b (a == b: distância ao ponto).
[[nodiscard]] double DistanceSquaredToSegment(double px, double py, Vec2 a, Vec2 b) noexcept {
    const double abx = b.x - a.x;
    const double aby = b.y - a.y;
    const double length2 = abx * abx + aby * aby;
    double t = 0;
    if (length2 > 0) {
        t = std::clamp(((px - a.x) * abx + (py - a.y) * aby) / length2, double{0}, double{1});
    }
    const double dx = px - (a.x + abx * t);
    const double dy = py - (a.y + aby * t);
    return dx * dx + dy * dy;
}

// Caixa do segmento engordada pelo raio, em pixels inteiros (semiaberta), dentro do canvas.
[[nodiscard]] RectI SegmentBox(Vec2 a, Vec2 b, double radius, const RectI& canvas_rect) noexcept {
    const RectI box(static_cast<int32_t>(std::floor(std::min(a.x, b.x) - radius)),
                    static_cast<int32_t>(std::floor(std::min(a.y, b.y) - radius)),
                    static_cast<int32_t>(std::ceil(std::max(a.x, b.x) + radius)) + 1,
                    static_cast<int32_t>(std::ceil(std::max(a.y, b.y) + radius)) + 1);
    return box.Intersected(canvas_rect);
}

// Marca na máscara os pixels do ladrilho (tx, ty) que o segmento alcança. O ladrilho só é criado
// quando o primeiro pixel entra, e é resolvido uma vez, fora do laço de pixel.
void StampSegmentInTile(SparseGrid& mask, int32_t tx, int32_t ty, const RectI& box, Vec2 a, Vec2 b,
                        double radius2) {
    const int32_t tile_left = tx * Tile::SIZE;
    const int32_t tile_top = ty * Tile::SIZE;
    const int32_t x_start = std::max(box.x0, tile_left);
    const int32_t x_end = std::min(box.x1, tile_left + Tile::SIZE);
    const int32_t y_start = std::max(box.y0, tile_top);
    const int32_t y_end = std::min(box.y1, tile_top + Tile::SIZE);

    Tile* tile = mask.GetTile(tx, ty);
    Color32* data = tile ? tile->Data() : nullptr;
    bool touched = false;
    for (int32_t y = y_start; y < y_end; ++y) {
        const double cy = PixelCenter(y);
        const size_t row = static_cast<size_t>(y - tile_top) * Tile::SIZE;
        for (int32_t x = x_start; x < x_end; ++x) {
            if (DistanceSquaredToSegment(PixelCenter(x), cy, a, b) > radius2) {
                continue;
            }
            if (!data) {
                tile = mask.GetOrCreateTile(tx, ty);
                data = tile->Data();
            }
            data[row + static_cast<size_t>(x - tile_left)] = kSelectedMaskPixel;
            touched = true;
        }
    }
    if (touched) {
        tile->MarkDirty();
    }
}

void StampSegment(SparseGrid& mask, Vec2 a, Vec2 b, double radius, const RectI& canvas_rect) {
    const RectI box = SegmentBox(a, b, radius, canvas_rect);
    if (box.IsEmpty()) {
        return;
    }
    const double radius2 = radius * radius;
    for (int32_t ty = box.y0 / Tile::SIZE; ty <= (box.y1 - 1) / Tile::SIZE; ++ty) {
        for (int32_t tx = box.x0 / Tile::SIZE; tx <= (box.x1 - 1) / Tile::SIZE; ++tx) {
            StampSegmentInTile(mask, tx, ty, box, a, b, radius2);
        }
    }
}

} // namespace

Selection SelectionFromStroke(const std::vector<Vec2>& points, double diameter_px,
                              int32_t canvas_w, int32_t canvas_h) {
    Selection selection;
    if (points.empty() || canvas_w <= 0 || canvas_h <= 0) {
        return selection;
    }
    const double radius = std::max(diameter_px, kMinSelectionStrokeDiameterPx) / 2;
    const RectI canvas_rect(0, 0, canvas_w, canvas_h);

    SparseGrid mask;
    if (points.size() == 1) {
        StampSegment(mask, points.front(), points.front(), radius, canvas_rect);
    }
    for (size_t i = 1; i < points.size(); ++i) {
        StampSegment(mask, points[i - 1], points[i], radius, canvas_rect);
    }

    const RectI bounds = mask.ContentBounds();
    selection.SelectMask(std::move(mask), bounds);
    return selection;
}

} // namespace Draw
