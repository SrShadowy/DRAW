#include "linework_rasterizer.hpp"
#include "linework_spline.hpp"
#include "../effects/blend_modes.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// Centro do pixel (x + 1/2, y + 1/2) e meia largura da rampa de antialiasing (rampa total = 1 px).
constexpr double kPixelCenterOffset = 0.5;
constexpr double kAaHalfWidthPx = 0.5;
// Abaixo deste raio o traço vira linha de 1 px e a pressão passa a controlar a opacidade.
constexpr double kMinVisibleRadiusPx = 0.5;
// Amostras distam <= 1 px: a cor do pixel vem da amostra mais próxima ao longo do segmento.
constexpr double kNearestSampleSplitT = 0.5;
constexpr double kNoCoverage = 0;
constexpr double kFullCoverage = 1;
constexpr double kSegmentStartT = 0;
constexpr double kSegmentEndT = 1;

int32_t FloorDivTile(int32_t v) noexcept {
    return (v >= 0) ? (v / Tile::SIZE) : -((-v + Tile::SIZE - 1) / Tile::SIZE);
}

// Buffers de um ladrilho, reaproveitados entre traços: cobertura máxima e cor do traço atual.
struct StrokeTileBuffer {
    std::vector<float> coverage = std::vector<float>(Tile::PIXEL_COUNT, 0);
    std::vector<Color32> color = std::vector<Color32>(Tile::PIXEL_COUNT);
    RectI touched;   // em coordenadas de canvas; só essa área é composta e zerada
};

// Cápsula de raio variável entre duas amostras, acumulada no buffer pelo máximo.
void AccumulateCapsule(const LineworkSample& a,
                       const LineworkSample& b,
                       const RectI& tile_rect,
                       StrokeTileBuffer& buf) {
    const double max_r = std::max({static_cast<double>(a.radius),
                                   static_cast<double>(b.radius),
                                   kMinVisibleRadiusPx}) + kAaHalfWidthPx;
    const RectI seg_rect(static_cast<int32_t>(std::floor(std::min(a.position.x, b.position.x) - max_r)),
                         static_cast<int32_t>(std::floor(std::min(a.position.y, b.position.y) - max_r)),
                         static_cast<int32_t>(std::ceil(std::max(a.position.x, b.position.x) + max_r)) + 1,
                         static_cast<int32_t>(std::ceil(std::max(a.position.y, b.position.y) + max_r)) + 1);
    const RectI area = seg_rect.Intersected(tile_rect);
    if (area.IsEmpty()) {
        return;
    }

    const Vec2 ab = b.position - a.position;
    const double len_sq = ab.LengthSquared();

    for (int32_t y = area.y0; y < area.y1; ++y) {
        const size_t row_off = static_cast<size_t>(y - tile_rect.y0) * Tile::SIZE;
        for (int32_t x = area.x0; x < area.x1; ++x) {
            const Vec2 p(x + kPixelCenterOffset, y + kPixelCenterOffset);
            const Vec2 ap = p - a.position;
            const double t = (len_sq > 0)
                ? std::clamp((ap.x * ab.x + ap.y * ab.y) / len_sq, kSegmentStartT, kSegmentEndT)
                : kSegmentStartT;
            const double dist = (ap - ab * t).Length();
            const double raw_r = a.radius + (b.radius - a.radius) * t;
            const double r = std::max(raw_r, kMinVisibleRadiusPx);
            double cov = std::clamp(r + kAaHalfWidthPx - dist, kNoCoverage, kFullCoverage);
            if (raw_r < kMinVisibleRadiusPx) {
                cov *= raw_r / kMinVisibleRadiusPx;
            }

            const size_t idx = row_off + static_cast<size_t>(x - tile_rect.x0);
            if (cov > buf.coverage[idx]) {
                buf.coverage[idx] = static_cast<float>(cov);
                buf.color[idx] = (t < kNearestSampleSplitT) ? a.color : b.color;
            }
        }
    }
    buf.touched = UnionRect(buf.touched, area);
}

// Compõe o traço acumulado no ladrilho e zera a área usada do buffer.
void FlushStroke(StrokeTileBuffer& buf, const RectI& tile_rect, SparseGrid& grid, int32_t tx, int32_t ty,
                 Tile*& tile) {
    if (buf.touched.IsEmpty()) {
        return;
    }
    // Resolvido uma vez por ladrilho, fora do laço de pixel (inviolável 4). Se nenhum pixel ganhar
    // cobertura, RasterizeTile remove o ladrilho vazio no fim.
    if (!tile) {
        tile = grid.GetOrCreateTile(tx, ty);
    }
    Color32* data = tile->Data();

    for (int32_t y = buf.touched.y0; y < buf.touched.y1; ++y) {
        const size_t row_off = static_cast<size_t>(y - tile_rect.y0) * Tile::SIZE;
        for (int32_t x = buf.touched.x0; x < buf.touched.x1; ++x) {
            const size_t idx = row_off + static_cast<size_t>(x - tile_rect.x0);
            const float cov = buf.coverage[idx];
            if (cov <= 0) {
                continue;
            }
            buf.coverage[idx] = 0;
            data[idx] = BlendMath::BlendNormal(data[idx], buf.color[idx], cov);
        }
    }
    buf.touched = RectI();
}

void RasterizeTile(const LineworkModel& model,
                   const std::vector<std::vector<LineworkSample>>& samples,
                   SparseGrid& grid,
                   int32_t tx,
                   int32_t ty,
                   StrokeTileBuffer& buf) {
    grid.RemoveTile(tx, ty);
    const RectI tile_rect(tx * Tile::SIZE, ty * Tile::SIZE, (tx + 1) * Tile::SIZE, (ty + 1) * Tile::SIZE);
    Tile* tile = nullptr;

    const auto& strokes = model.Strokes();
    for (size_t s = 0; s < strokes.size(); ++s) {
        if (strokes[s].bounds.Intersected(tile_rect).IsEmpty()) {
            continue;
        }
        const auto& pts = samples[s];
        if (pts.size() == 1) {
            AccumulateCapsule(pts[0], pts[0], tile_rect, buf);
        }
        for (size_t i = 1; i < pts.size(); ++i) {
            AccumulateCapsule(pts[i - 1], pts[i], tile_rect, buf);
        }
        FlushStroke(buf, tile_rect, grid, tx, ty, tile);
    }

    if (tile) {
        tile->MarkDirty();
        if (tile->IsCompletelyTransparent()) {
            grid.RemoveTile(tx, ty);
        }
    }
}

} // namespace

std::vector<TileCoord> RasterizeLinework(const LineworkModel& model, SparseGrid& grid, const RectI& dirty) {
    std::vector<TileCoord> processed;
    if (dirty.IsEmpty()) {
        return processed;
    }

    const int32_t tx0 = FloorDivTile(dirty.x0);
    const int32_t ty0 = FloorDivTile(dirty.y0);
    const int32_t tx1 = FloorDivTile(dirty.x1 - 1);
    const int32_t ty1 = FloorDivTile(dirty.y1 - 1);
    // Os ladrilhos são limpos inteiros, então todo traço que toca QUALQUER parte deles precisa ser
    // repintado — não só os que tocam `dirty`. Amostragem uma vez por chamada, não por ladrilho.
    const RectI tile_aligned(tx0 * Tile::SIZE, ty0 * Tile::SIZE, (tx1 + 1) * Tile::SIZE, (ty1 + 1) * Tile::SIZE);
    const auto& strokes = model.Strokes();
    std::vector<std::vector<LineworkSample>> samples(strokes.size());
    for (size_t s = 0; s < strokes.size(); ++s) {
        if (!strokes[s].bounds.Intersected(tile_aligned).IsEmpty()) {
            samples[s] = SampleStroke(strokes[s]);
        }
    }

    StrokeTileBuffer buf;
    for (int32_t ty = ty0; ty <= ty1; ++ty) {
        for (int32_t tx = tx0; tx <= tx1; ++tx) {
            RasterizeTile(model, samples, grid, tx, ty, buf);
            processed.emplace_back(tx, ty);
        }
    }
    return processed;
}

std::vector<TileCoord> RasterizeAllLinework(const LineworkModel& model, SparseGrid& grid) {
    grid.Clear();
    return RasterizeLinework(model, grid, model.TotalBounds());
}

std::vector<TileCoord> RasterizeLineworkInCanvas(const LineworkModel& model, SparseGrid& grid,
                                                 int32_t canvas_w, int32_t canvas_h) {
    grid.Clear();
    const RectI visible = model.TotalBounds().Intersected(RectI(0, 0, canvas_w, canvas_h));
    return RasterizeLinework(model, grid, visible);
}

} // namespace Draw
