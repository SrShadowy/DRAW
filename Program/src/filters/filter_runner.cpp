#include "filter_runner.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace Draw {

namespace {

void CaptureTilesInRect(const Canvas& canvas,
                        const Layer& layer,
                        RectI rect,
                        float expand_margin,
                        std::unordered_map<uint64_t, TilePtr>& out_base_tiles) {
    if (expand_margin > 0.0f) {
        rect = rect.Expanded(static_cast<int32_t>(std::ceil(expand_margin)));
    }
    rect = rect.ClampedTo(0, 0, canvas.Width(), canvas.Height());
    if (rect.IsEmpty()) {
        return;
    }

    const int32_t tx0 = rect.x0 / Tile::SIZE;
    const int32_t ty0 = rect.y0 / Tile::SIZE;
    const int32_t tx1 = std::min((canvas.Width() - 1) / Tile::SIZE, rect.x1 / Tile::SIZE);
    const int32_t ty1 = std::min((canvas.Height() - 1) / Tile::SIZE, rect.y1 / Tile::SIZE);

    for (int32_t ty = ty0; ty <= ty1; ++ty) {
        for (int32_t tx = tx0; tx <= tx1; ++tx) {
            const uint64_t k = SparseGrid::MakeKey(tx, ty);
            const Tile* t = layer.Grid().GetTile(tx, ty);
            out_base_tiles[k] = t ? std::make_shared<Tile>(*t) : nullptr;
        }
    }
}

template <typename PixelOp>
void ApplyPixelFilterOverBaseTiles(const Canvas& canvas,
                                   Layer& layer,
                                   const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                                   std::vector<std::pair<int32_t, int32_t>>& out_dirty,
                                   PixelOp&& transform_pixel) {
    const Selection& sel = canvas.GetSelection();
    const bool has_sel = sel.HasSelection();

    for (const auto& [key, orig_t] : base_tiles) {
        if (!orig_t || orig_t->IsCompletelyTransparent()) {
            continue;
        }

        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        Tile* cur = layer.Grid().GetOrCreateTile(tx, ty);
        if (!cur) {
            continue;
        }

        const Color32* src = orig_t->Data();
        Color32* dst = cur->Data();
        const int32_t base_x = tx * Tile::SIZE;
        const int32_t base_y = ty * Tile::SIZE;

        for (int32_t py = 0; py < Tile::SIZE; ++py) {
            const int32_t cy = base_y + py;
            const size_t row_idx = static_cast<size_t>(py) * Tile::SIZE;

            for (int32_t px = 0; px < Tile::SIZE; ++px) {
                const size_t idx = row_idx + static_cast<size_t>(px);
                if (has_sel && !sel.IsSelected(base_x + px, cy)) {
                    dst[idx] = src[idx];
                } else {
                    dst[idx] = transform_pixel(src[idx]);
                }
            }
        }

        cur->BumpRevision();
        out_dirty.push_back({tx, ty});
    }

    layer.BumpRevision();
}

RectI ComputeBlurTargetBounds(const Canvas& canvas,
                              const std::unordered_map<uint64_t, TilePtr>& base_tiles) {
    const Selection& sel = canvas.GetSelection();
    if (sel.HasSelection()) {
        return sel.Bounds();
    }

    int32_t min_x = canvas.Width();
    int32_t min_y = canvas.Height();
    int32_t max_x = 0;
    int32_t max_y = 0;
    bool found_any = false;

    for (const auto& [key, orig_t] : base_tiles) {
        if (!orig_t || orig_t->IsCompletelyTransparent()) {
            continue;
        }
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        min_x = std::min(min_x, tx * Tile::SIZE);
        min_y = std::min(min_y, ty * Tile::SIZE);
        max_x = std::max(max_x, (tx + 1) * Tile::SIZE);
        max_y = std::max(max_y, (ty + 1) * Tile::SIZE);
        found_any = true;
    }

    if (!found_any) {
        return RectI();
    }
    return RectI(min_x, min_y, max_x, max_y).ClampedTo(0, 0, canvas.Width(), canvas.Height());
}

void PopulateBlurSourceBuffer(const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                              const RectI& work_rect,
                              std::vector<Color32>& src_buf) {
    const int32_t w = work_rect.Width();
    for (const auto& [key, orig_t] : base_tiles) {
        if (!orig_t) {
            continue;
        }
        const int32_t tile_x = SparseGrid::KeyToTileX(key) * Tile::SIZE;
        const int32_t tile_y = SparseGrid::KeyToTileY(key) * Tile::SIZE;
        const RectI tile_rect(tile_x, tile_y, tile_x + Tile::SIZE, tile_y + Tile::SIZE);
        const RectI intersect = work_rect.Intersected(tile_rect);
        if (intersect.IsEmpty()) {
            continue;
        }

        const Color32* t_data = orig_t->Data();
        const int32_t span = intersect.Width();
        for (int32_t y = intersect.y0; y < intersect.y1; ++y) {
            const int32_t src_row = y - tile_y;
            const int32_t src_col = intersect.x0 - tile_x;
            const int32_t dst_row = y - work_rect.y0;
            const int32_t dst_col = intersect.x0 - work_rect.x0;

            const Color32* src_ptr = t_data + static_cast<size_t>(src_row) * Tile::SIZE + src_col;
            Color32* dst_ptr = src_buf.data() + static_cast<size_t>(dst_row) * w + dst_col;
            std::memcpy(dst_ptr, src_ptr, static_cast<size_t>(span) * sizeof(Color32));
        }
    }
}

void WriteBlurOutputTiles(const Canvas& canvas,
                          const RectI& work_rect,
                          const std::vector<Color32>& dst_buf,
                          const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                          std::unordered_map<uint64_t, TilePtr>& out_computed_tiles,
                          std::vector<std::pair<int32_t, int32_t>>& out_dirty) {
    const Selection& sel = canvas.GetSelection();
    const bool has_sel = sel.HasSelection();
    const int32_t w = work_rect.Width();

    const int32_t tx0 = work_rect.x0 / Tile::SIZE;
    const int32_t ty0 = work_rect.y0 / Tile::SIZE;
    const int32_t tx1 = std::min((canvas.Width() - 1) / Tile::SIZE, work_rect.x1 / Tile::SIZE);
    const int32_t ty1 = std::min((canvas.Height() - 1) / Tile::SIZE, work_rect.y1 / Tile::SIZE);

    for (int32_t ty = ty0; ty <= ty1; ++ty) {
        for (int32_t tx = tx0; tx <= tx1; ++tx) {
            const int32_t tile_x = tx * Tile::SIZE;
            const int32_t tile_y = ty * Tile::SIZE;
            const RectI tile_rect(tile_x, tile_y, tile_x + Tile::SIZE, tile_y + Tile::SIZE);
            const RectI intersect = work_rect.Intersected(tile_rect);
            if (intersect.IsEmpty()) {
                continue;
            }

            const uint64_t key = SparseGrid::MakeKey(tx, ty);
            TilePtr cur = std::make_shared<Tile>();
            if (has_sel) {
                auto it_orig = base_tiles.find(key);
                if (it_orig != base_tiles.end() && it_orig->second) {
                    *cur = *it_orig->second;
                }
            }

            Color32* t_data = cur->Data();
            const int32_t span = intersect.Width();
            for (int32_t y = intersect.y0; y < intersect.y1; ++y) {
                const int32_t dst_row = y - tile_y;
                const int32_t dst_col = intersect.x0 - tile_x;
                const int32_t src_row = y - work_rect.y0;
                const int32_t src_col = intersect.x0 - work_rect.x0;

                Color32* t_ptr = t_data + static_cast<size_t>(dst_row) * Tile::SIZE + dst_col;
                const Color32* b_ptr = dst_buf.data() + static_cast<size_t>(src_row) * w + src_col;

                if (!has_sel) {
                    std::memcpy(t_ptr, b_ptr, static_cast<size_t>(span) * sizeof(Color32));
                } else {
                    for (int32_t i = 0; i < span; ++i) {
                        if (sel.IsSelected(intersect.x0 + i, y)) {
                            t_ptr[i] = b_ptr[i];
                        }
                    }
                }
            }

            cur->BumpRevision();
            out_computed_tiles[key] = cur;
            out_dirty.push_back({tx, ty});
        }
    }
}

} // namespace

void FilterRunner::CaptureLayerTiles(const Canvas& canvas,
                                     const Layer& layer,
                                     std::unordered_map<uint64_t, TilePtr>& out_base_tiles,
                                     float expand_margin) {
    out_base_tiles.clear();
    const auto& sel = canvas.GetSelection();

    if (sel.HasSelection()) {
        CaptureTilesInRect(canvas, layer, sel.Bounds(), expand_margin, out_base_tiles);
        return;
    }

    if (expand_margin <= 0.0f) {
        for (const auto& [k, t] : layer.Grid().Tiles()) {
            if (t && !t->IsCompletelyTransparent()) {
                out_base_tiles[k] = std::make_shared<Tile>(*t);
            }
        }
        return;
    }

    const RectI rect = layer.Grid().ContentBounds();
    if (!rect.IsEmpty()) {
        CaptureTilesInRect(canvas, layer, rect, expand_margin, out_base_tiles);
    }
}

void FilterRunner::RestoreTiles(Layer& layer,
                                const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                                std::vector<std::pair<int32_t, int32_t>>& out_dirty) {
    for (const auto& [key, orig_t] : base_tiles) {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);

        if (orig_t) {
            Tile* cur = layer.Grid().GetOrCreateTile(tx, ty);
            if (cur) {
                std::memcpy(cur->Data(), orig_t->Data(), Tile::BYTE_SIZE);
                cur->BumpRevision();
            }
        } else {
            layer.Grid().RemoveTile(tx, ty);
        }
        out_dirty.push_back({tx, ty});
    }

    layer.Grid().PruneEmptyTiles();
    layer.BumpRevision();
}

void FilterRunner::ApplyBrightnessContrast(Canvas& canvas,
                                           Layer& layer,
                                           int brightness,
                                           int contrast,
                                           const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                                           std::vector<std::pair<int32_t, int32_t>>& out_dirty) {
    if (brightness == 0 && contrast == 0) {
        RestoreTiles(layer, base_tiles, out_dirty);
        return;
    }

    std::array<uint8_t, 256> lut;
    FilterMath::BuildBrightnessContrastLut(brightness, contrast, lut);

    ApplyPixelFilterOverBaseTiles(canvas, layer, base_tiles, out_dirty, [&lut](Color32 px) noexcept {
        return FilterMath::ApplyLut(px, lut);
    });
}

void FilterRunner::ApplyHueSaturation(Canvas& canvas,
                                        Layer& layer,
                                        int hue_deg,
                                        int sat_percent,
                                        int val_percent,
                                        const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                                        std::vector<std::pair<int32_t, int32_t>>& out_dirty) {
    if (hue_deg == 0 && sat_percent == 0 && val_percent == 0) {
        RestoreTiles(layer, base_tiles, out_dirty);
        return;
    }

    ApplyPixelFilterOverBaseTiles(
        canvas, layer, base_tiles, out_dirty,
        [hue_deg, sat_percent, val_percent](Color32 px) noexcept {
            return FilterMath::ApplyHsvAdjustment(px, hue_deg, sat_percent, val_percent);
        });
}

void FilterRunner::ComputeGaussianBlur(const Canvas& canvas,
                                       const Layer& /*layer*/,
                                       float radius,
                                       const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                                       std::unordered_map<uint64_t, TilePtr>& out_computed_tiles,
                                       std::vector<std::pair<int32_t, int32_t>>& out_dirty) {
    out_computed_tiles.clear();
    out_dirty.clear();

    if (radius <= 0.1f) {
        for (const auto& [key, orig_t] : base_tiles) {
            if (!orig_t) {
                continue;
            }
            out_computed_tiles[key] = std::make_shared<Tile>(*orig_t);
            out_dirty.push_back({SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key)});
        }
        return;
    }

    const RectI bounds = ComputeBlurTargetBounds(canvas, base_tiles);
    if (bounds.IsEmpty()) {
        return;
    }

    const int32_t margin = static_cast<int32_t>(std::ceil(radius * 2.5f));
    const RectI work_rect = bounds.Expanded(margin).ClampedTo(0, 0, canvas.Width(), canvas.Height());
    const int32_t w = work_rect.Width();
    const int32_t h = work_rect.Height();
    if (w <= 0 || h <= 0) {
        return;
    }

    std::vector<Color32> src_buf(static_cast<size_t>(w) * h, Color32::Transparent());
    std::vector<Color32> dst_buf(static_cast<size_t>(w) * h, Color32::Transparent());

    PopulateBlurSourceBuffer(base_tiles, work_rect, src_buf);
    FilterMath::SeparableGaussianBlur(src_buf.data(), dst_buf.data(), w, h, radius);
    WriteBlurOutputTiles(canvas, work_rect, dst_buf, base_tiles, out_computed_tiles, out_dirty);
}

void FilterRunner::ApplyGaussianBlur(Canvas& canvas,
                                     Layer& layer,
                                     float radius,
                                     const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                                     std::vector<std::pair<int32_t, int32_t>>& out_dirty) {
    if (radius <= 0.1f) {
        RestoreTiles(layer, base_tiles, out_dirty);
        return;
    }

    std::unordered_map<uint64_t, TilePtr> computed;
    ComputeGaussianBlur(canvas, layer, radius, base_tiles, computed, out_dirty);

    for (const auto& [key, tile] : computed) {
        if (!tile) {
            continue;
        }
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        Tile* cur = layer.Grid().GetOrCreateTile(tx, ty);
        if (cur) {
            *cur = *tile;
            cur->BumpRevision();
        }
    }

    layer.Grid().PruneEmptyTiles();
    layer.BumpRevision();
}

} // namespace Draw
