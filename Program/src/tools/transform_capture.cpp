#include "transform_capture.hpp"
#include "../render/renderer.hpp"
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
    SnapshotGridRegion(layer ? &layer->Grid() : nullptr, rect, orig_tiles, only_missing);
}

void SnapshotGridRegion(const SparseGrid* grid,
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
            // O retrato DIVIDE o ladrilho com a grade em vez de copiar 256 KB (ver
            // SparseGrid::ShareTiles): a transformação escreve pela grade, que copia antes.
            const auto found = grid ? grid->Tiles().find(k) : decltype(grid->Tiles().find(k)){};
            orig_tiles[k] = (grid && found != grid->Tiles().end()) ? found->second : nullptr;
        }
    }
}

QImage CaptureAndClearLayerRegion(Layer& layer,
                                  const RectI& src_rect,
                                  const Selection* selection) {
    return CaptureAndClearGridRegion(layer.Grid(), src_rect, selection);
}

QImage CaptureAndClearGridRegion(SparseGrid& grid,
                                 const RectI& src_rect,
                                 const Selection* selection) {
    const int sw = std::max(1, src_rect.Width());
    const int sh = std::max(1, src_rect.Height());
    const int32_t rx0 = src_rect.x0;
    const int32_t ry0 = src_rect.y0;
    const int32_t rx1 = rx0 + sw;
    const int32_t ry1 = ry0 + sh;

    QImage captured(sw, sh, kCaptureFormat);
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
            Tile* tile = grid.GetTile(tx, ty);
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

    grid.PruneEmptyTiles();
    return captured;
}

void RestoreTileSnapshot(Layer& layer, const std::unordered_map<uint64_t, TilePtr>& orig_tiles) {
    RestoreGridSnapshot(layer.Grid(), orig_tiles);
}

void RestoreGridSnapshot(SparseGrid& grid, const std::unordered_map<uint64_t, TilePtr>& orig_tiles) {
    for (const auto& [key, tile] : orig_tiles) {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        if (tile) {
            *grid.GetOrCreateTile(tx, ty) = *tile;
        } else {
            grid.RemoveTile(tx, ty);
        }
    }
}

QImage CaptureLayerPlanes(Layer& layer, const RectI& src_rect, const Selection* selection,
                          TransformPlanes& planes) {
    planes.orig_mask_tiles.clear();
    planes.orig_wet_tiles.clear();

    // A tinta molhada do trecho seca: o plano de umidade guarda relógio, não cor, e não tem como
    // ser reamostrado. Deixá-lo no lugar faria o próximo traço "pegar" tinta que já saiu dali.
    if (layer.WetGrid().ActiveTileCount() > 0) {
        SnapshotGridRegion(&layer.WetGrid(), src_rect, planes.orig_wet_tiles, /*only_missing=*/false);
        (void)CaptureAndClearGridRegion(layer.WetGrid(), src_rect, selection);
    }
    if (!layer.HasMask()) {
        return QImage();
    }
    SnapshotGridRegion(&layer.MaskGrid(), src_rect, planes.orig_mask_tiles, /*only_missing=*/false);
    return CaptureAndClearGridRegion(layer.MaskGrid(), src_rect, selection);
}

QImage HiddenByMask(const QImage& image, const QImage& mask) {
    constexpr int kOpaque = 255;
    QImage out = image;
    for (int y = 0; y < out.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(out.scanLine(y));
        const QRgb* hidden = reinterpret_cast<const QRgb*>(mask.constScanLine(y));
        for (int x = 0; x < out.width(); ++x) {
            const int alpha = qAlpha(row[x]) * (kOpaque - qAlpha(hidden[x])) / kOpaque;
            row[x] = qRgba(qRed(row[x]), qGreen(row[x]), qBlue(row[x]), alpha);
        }
    }
    return out;
}

void PlaceLayerMask(Layer& layer, const QImage& reshaped_mask, const RectI& destination,
                    TransformPlanes& planes) {
    if (reshaped_mask.isNull() || !layer.HasMask()) {
        return;
    }
    SnapshotGridRegion(&layer.MaskGrid(), destination, planes.orig_mask_tiles, /*only_missing=*/true);
    BlitImageToGrid(layer.MaskGrid(), reshaped_mask, destination.x0, destination.y0);
    layer.MaskGrid().PruneEmptyTiles();
}

void RestoreLayerPlanes(Layer& layer, const TransformPlanes& planes) {
    RestoreGridSnapshot(layer.MaskGrid(), planes.orig_mask_tiles);
    RestoreGridSnapshot(layer.WetGrid(), planes.orig_wet_tiles);
}

RectI ResolveGroupSourceRect(const Canvas& canvas, const std::vector<Layer*>& layers) {
    if (canvas.GetSelection().HasSelection()) {
        return canvas.GetSelection().Bounds();
    }
    RectI united;
    for (Layer* layer : layers) {
        layer->Grid().PruneEmptyTiles();
        const RectI bounds = layer->Grid().ContentBounds();
        if (bounds.IsEmpty()) {
            continue;
        }
        if (united.IsEmpty()) {
            united = bounds;
            continue;
        }
        united = RectI(std::min(united.x0, bounds.x0), std::min(united.y0, bounds.y0),
                       std::max(united.x1, bounds.x1), std::max(united.y1, bounds.y1));
    }
    return united;
}

QImage ComposeLayersPreview(const Canvas& canvas,
                            const std::vector<int>& layer_ids,
                            const RectI& src_rect,
                            const Selection* selection) {
    const int sw = std::max(1, src_rect.Width());
    const int sh = std::max(1, src_rect.Height());
    const int32_t rx0 = src_rect.x0;
    const int32_t ry0 = src_rect.y0;
    const int32_t rx1 = rx0 + sw;
    const int32_t ry1 = ry0 + sh;

    QImage preview(sw, sh, kCaptureFormat);
    preview.fill(Qt::transparent);

    const bool has_selection = (selection != nullptr && selection->HasSelection());
    const LayerFilter accept = [&layer_ids](const Layer& layer) {
        return std::find(layer_ids.begin(), layer_ids.end(), layer.Id()) != layer_ids.end();
    };
    std::vector<TileRef> refs;
    std::vector<Color32> composed(Tile::PIXEL_COUNT);

    for (int32_t ty = FloorTileCoord(ry0); ty <= FloorTileCoord(ry1 - 1); ++ty) {
        const int32_t tile_top = ty * Tile::SIZE;
        const int32_t cy0 = std::max(ry0, tile_top);
        const int32_t cy1 = std::min(ry1, tile_top + Tile::SIZE);

        for (int32_t tx = FloorTileCoord(rx0); tx <= FloorTileCoord(rx1 - 1); ++tx) {
            if (!Renderer::ComposeTileStraight(canvas, tx, ty, accept, refs, composed.data())) {
                continue;
            }
            const int32_t tile_left = tx * Tile::SIZE;
            const int32_t cx0 = std::max(rx0, tile_left);
            const int32_t cx1 = std::min(rx1, tile_left + Tile::SIZE);

            for (int32_t cy = cy0; cy < cy1; ++cy) {
                QRgb* scan = reinterpret_cast<QRgb*>(preview.scanLine(cy - ry0));
                const Color32* row = composed.data() + static_cast<size_t>(cy - tile_top) * Tile::SIZE;
                for (int32_t cx = cx0; cx < cx1; ++cx) {
                    if (has_selection && !selection->IsSelected(cx, cy)) {
                        continue;
                    }
                    const Color32 pixel = row[cx - tile_left];
                    if (pixel.a > 0) {
                        scan[cx - rx0] = qRgba(pixel.r, pixel.g, pixel.b, pixel.a);
                    }
                }
            }
        }
    }
    return preview;
}

void BlitImageToLayer(Layer& layer, const QImage& img, int32_t dst_x0, int32_t dst_y0) {
    BlitImageToGrid(layer.Grid(), img, dst_x0, dst_y0);
}

void BlitImageToGrid(SparseGrid& grid, const QImage& img, int32_t dst_x0, int32_t dst_y0) {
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
                        tile = grid.GetOrCreateTile(tx, ty);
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
