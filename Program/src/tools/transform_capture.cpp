#include "transform_capture.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

int32_t FloorTileCoord(int32_t pixel_coord) noexcept {
    return static_cast<int32_t>(std::floor(static_cast<double>(pixel_coord) / Tile::SIZE));
}

} // namespace

RectI ResolveTransformSourceRect(const Canvas& canvas, Layer& layer, bool respect_selection) {
    if (respect_selection && canvas.GetSelection().HasSelection()) {
        return canvas.GetSelection().Bounds();
    }

    layer.Grid().PruneEmptyTiles();
    const RectI bounds = layer.Grid().ContentBounds();
    if (!bounds.IsEmpty()) {
        return bounds;
    }

    const int cw = canvas.Width();
    const int ch = canvas.Height();
    return RectI(cw / 4, ch / 4, (cw * 3) / 4, (ch * 3) / 4);
}

void SnapshotTileRegion(const Layer* layer,
                        const RectI& rect,
                        std::unordered_map<uint64_t, TilePtr>& orig_tiles,
                        bool only_missing) {
    const int32_t tx0 = FloorTileCoord(rect.x0);
    const int32_t ty0 = FloorTileCoord(rect.y0);
    const int32_t tx1 = FloorTileCoord(rect.x1);
    const int32_t ty1 = FloorTileCoord(rect.y1);

    for (int32_t ty = ty0; ty <= ty1; ++ty) {
        for (int32_t tx = tx0; tx <= tx1; ++tx) {
            const uint64_t k = SparseGrid::MakeKey(tx, ty);
            if (only_missing && orig_tiles.find(k) != orig_tiles.end()) {
                continue;
            }
            const Tile* t = layer ? layer->Grid().GetTile(tx, ty) : nullptr;
            orig_tiles[k] = t ? std::make_shared<Tile>(*t) : nullptr;
        }
    }
}

QImage CaptureAndClearLayerRegion(Layer& layer,
                                  const RectI& src_rect,
                                  const Selection* selection) {
    const int sw = std::max(1, src_rect.Width());
    const int sh = std::max(1, src_rect.Height());
    const int32_t rx0 = src_rect.x0;
    const int32_t ry0 = src_rect.y0;
    const int32_t rx1 = rx0 + sw;
    const int32_t ry1 = ry0 + sh;

    QImage captured(sw, sh, QImage::Format_ARGB32_Premultiplied);
    captured.fill(Qt::transparent);

    const bool has_selection = (selection != nullptr && selection->HasSelection());
    const int32_t tx0 = FloorTileCoord(rx0);
    const int32_t ty0 = FloorTileCoord(ry0);
    const int32_t tx1 = FloorTileCoord(rx1 - 1);
    const int32_t ty1 = FloorTileCoord(ry1 - 1);

    for (int32_t ty = ty0; ty <= ty1; ++ty) {
        const int32_t tile_top = ty * Tile::SIZE;
        const int32_t cy0 = std::max(ry0, tile_top);
        const int32_t cy1 = std::min(ry1, tile_top + Tile::SIZE);

        for (int32_t tx = tx0; tx <= tx1; ++tx) {
            Tile* tile = layer.Grid().GetTile(tx, ty);
            if (!tile) {
                continue;
            }

            const int32_t tile_left = tx * Tile::SIZE;
            const int32_t cx0 = std::max(rx0, tile_left);
            const int32_t cx1 = std::min(rx1, tile_left + Tile::SIZE);
            Color32* tdata = tile->Data();
            bool modified = false;

            for (int32_t cy = cy0; cy < cy1; ++cy) {
                QRgb* scan = reinterpret_cast<QRgb*>(captured.scanLine(cy - ry0));
                Color32* row = tdata + static_cast<size_t>(cy - tile_top) * Tile::SIZE;
                for (int32_t cx = cx0; cx < cx1; ++cx) {
                    if (has_selection && !selection->IsSelected(cx, cy)) {
                        continue;
                    }
                    Color32& pixel = row[cx - tile_left];
                    if (pixel.a > 0) {
                        scan[cx - rx0] = qRgba(pixel.r, pixel.g, pixel.b, pixel.a);
                        pixel = Color32(0, 0, 0, 0);
                        modified = true;
                    }
                }
            }

            if (modified) {
                tile->MarkDirty();
            }
        }
    }

    layer.Grid().PruneEmptyTiles();
    return captured;
}

void BlitImageToLayer(Layer& layer, const QImage& img, int32_t dst_x0, int32_t dst_y0) {
    if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
        return;
    }

    const int32_t rx0 = dst_x0;
    const int32_t ry0 = dst_y0;
    const int32_t rx1 = rx0 + img.width();
    const int32_t ry1 = ry0 + img.height();

    const int32_t tx0 = FloorTileCoord(rx0);
    const int32_t ty0 = FloorTileCoord(ry0);
    const int32_t tx1 = FloorTileCoord(rx1 - 1);
    const int32_t ty1 = FloorTileCoord(ry1 - 1);

    for (int32_t ty = ty0; ty <= ty1; ++ty) {
        const int32_t tile_top = ty * Tile::SIZE;
        const int32_t cy0 = std::max(ry0, tile_top);
        const int32_t cy1 = std::min(ry1, tile_top + Tile::SIZE);

        for (int32_t tx = tx0; tx <= tx1; ++tx) {
            const int32_t tile_left = tx * Tile::SIZE;
            const int32_t cx0 = std::max(rx0, tile_left);
            const int32_t cx1 = std::min(rx1, tile_left + Tile::SIZE);
            Tile* tile = nullptr;

            for (int32_t cy = cy0; cy < cy1; ++cy) {
                const QRgb* scan = reinterpret_cast<const QRgb*>(img.scanLine(cy - ry0));
                Color32* row = tile ? (tile->Data() + static_cast<size_t>(cy - tile_top) * Tile::SIZE) : nullptr;
                for (int32_t cx = cx0; cx < cx1; ++cx) {
                    const QRgb val = scan[cx - rx0];
                    const uint8_t a = qAlpha(val);
                    if (a == 0) {
                        continue;
                    }
                    if (!tile) {
                        tile = layer.Grid().GetOrCreateTile(tx, ty);
                        row = tile->Data() + static_cast<size_t>(cy - tile_top) * Tile::SIZE;
                    }
                    row[cx - tile_left] = Color32(qRed(val), qGreen(val), qBlue(val), a);
                }
            }

            if (tile) {
                tile->MarkDirty();
            }
        }
    }
}

} // namespace Draw
