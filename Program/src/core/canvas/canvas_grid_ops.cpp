#include "canvas_grid_ops.hpp"
#include "../effects/blend_modes.hpp"
#include <cmath>
#include <limits>

namespace Draw {

namespace {

constexpr uint8_t kOpaqueAlpha = 255;

} // namespace

SparseGrid CropGridToCanvas(const SparseGrid& grid, int32_t off_x, int32_t off_y, int32_t new_w, int32_t new_h) {
    SparseGrid new_grid;
    constexpr int32_t kUnsetTileCoord = std::numeric_limits<int32_t>::min();
    int32_t last_tx = kUnsetTileCoord;
    int32_t last_ty = kUnsetTileCoord;
    Tile* dst_tile = nullptr;

    grid.ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& tile) {
        const int32_t base_x = tx * Tile::SIZE;
        const int32_t base_y = ty * Tile::SIZE;
        const Color32* src = tile.Data();

        for (int32_t py = 0; py < Tile::SIZE; ++py) {
            const int32_t target_y = (base_y + py) - off_y;
            if (target_y < 0 || target_y >= new_h) {
                continue;
            }
            const int32_t dty = target_y >> Tile::COORD_SHIFT;
            const int32_t lpy = target_y & Tile::COORD_MASK;

            for (int32_t px = 0; px < Tile::SIZE; ++px) {
                const int32_t target_x = (base_x + px) - off_x;
                if (target_x < 0 || target_x >= new_w) {
                    continue;
                }
                const Color32& c = src[static_cast<size_t>(py) * Tile::SIZE + px];
                if (c.a == 0) {
                    continue;
                }
                const int32_t dtx = target_x >> Tile::COORD_SHIFT;
                if (dtx != last_tx || dty != last_ty || !dst_tile) {
                    last_tx = dtx;
                    last_ty = dty;
                    dst_tile = new_grid.GetOrCreateTile(dtx, dty);
                }
                dst_tile->SetPixel(target_x & Tile::COORD_MASK, lpy, c);
                dst_tile->MarkDirty();
            }
        }
    });

    return new_grid;
}

void CropLayerMask(Layer& layer, int32_t off_x, int32_t off_y, int32_t new_w, int32_t new_h) {
    if (layer.HasMask()) {
        layer.MaskGrid() = CropGridToCanvas(layer.MaskGrid(), off_x, off_y, new_w, new_h);
        layer.MaskGrid().PruneEmptyTiles();
    }
}

void CropSingleLayerGrid(Layer& layer,
                         int32_t off_x,
                         int32_t off_y,
                         int32_t new_w,
                         int32_t new_h) {
    layer.Grid() = CropGridToCanvas(layer.Grid(), off_x, off_y, new_w, new_h);
    layer.Grid().PruneEmptyTiles();
    if (layer.WetGrid().ActiveTileCount() > 0) {
        layer.WetGrid() = CropGridToCanvas(layer.WetGrid(), off_x, off_y, new_w, new_h);
    }
    layer.BumpRevision();
}

void BakeMaskTile(Tile& color, const Tile& mask) noexcept {
    Color32* pixels = color.Data();
    const Color32* hidden = mask.Data();
    for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
        const uint32_t shown = kOpaqueAlpha - hidden[i].a;
        pixels[i].a = static_cast<uint8_t>((static_cast<uint32_t>(pixels[i].a) * shown) / kOpaqueAlpha);
    }
    color.MarkDirty();
}

void BakeLayerMask(Layer& layer) {
    if (!layer.HasMask()) {
        return;
    }
    // Cada ladrilho é resolvido uma vez, fora do laço de pixel. Máscara desativada não esconde: sai
    // sem mexer nos pixels, que é o que estava na tela.
    for (const auto& [key, mask_tile] : layer.MaskGrid().Tiles()) {
        Tile* color = (mask_tile && layer.MaskHides()) ? layer.Grid().GetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key))
                                : nullptr;
        if (color) {
            BakeMaskTile(*color, *mask_tile);
        }
    }
    layer.Grid().PruneEmptyTiles();
    layer.MaskGrid().Clear();
    layer.EnableMask(false);
    layer.SetMaskPaintTarget(false);
    layer.BumpRevision();
}

bool HasLookToBake(const Layer& layer) noexcept {
    return layer.HasLayerColor() || layer.Opacity() < 1.0f;
}

void BakeLayerLook(Layer& layer) {
    if (!HasLookToBake(layer)) {
        return;
    }
    const float opacity = layer.Opacity();
    const bool has_layer_color = layer.HasLayerColor();
    const Color32 layer_color = layer.LayerColor();
    const Color32 sub_color = layer.SubColor();
    layer.Grid().ForEachTile([&](int32_t, int32_t, Tile& tile) {
        Color32* pixels = tile.Data();
        for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
            if (pixels[i].a == 0) {
                continue;
            }
            if (has_layer_color) {
                pixels[i] = ApplyLayerColor(pixels[i], layer_color, sub_color);
            }
            pixels[i].a = static_cast<uint8_t>(std::lround(static_cast<float>(pixels[i].a) * opacity));
        }
        tile.MarkDirty();
    });
    layer.Grid().PruneEmptyTiles();
    layer.SetLayerColorEnabled(false);
    layer.SetOpacity(1.0f);
}

void BlendLayerTileDown(const Layer& src_layer,
                        Layer& dst_layer,
                        int32_t canvas_w,
                        int32_t canvas_h,
                        int32_t tx,
                        int32_t ty,
                        const Tile& src_tile) {
    const int32_t base_x = tx * Tile::SIZE;
    const int32_t base_y = ty * Tile::SIZE;
    const Color32* src_data = src_tile.Data();
    const float src_opacity = src_layer.Opacity();
    const BlendMode src_mode = src_layer.Mode();
    const bool has_layer_color = src_layer.HasLayerColor();
    const Color32 layer_color = src_layer.LayerColor();
    const Color32 sub_color = src_layer.SubColor();
    // Recortada sobre a própria base: pinta como se a base fosse opaca e fica com a transparência dela,
    // como o compositor. Se a de baixo também é recortada, as duas seguem recortadas pela mesma base.
    const bool clipped_to_dst = src_layer.IsClippingGroup() && !dst_layer.IsClippingGroup();

    Tile* dst_tile = dst_layer.Grid().GetTile(tx, ty);
    Color32* dst_data = dst_tile ? dst_tile->Data() : nullptr;
    bool modified = false;

    for (int32_t py = 0; py < Tile::SIZE; ++py) {
        if (base_y + py >= canvas_h) {
            break;
        }
        const size_t row_off = static_cast<size_t>(py) * Tile::SIZE;

        for (int32_t px = 0; px < Tile::SIZE; ++px) {
            if (base_x + px >= canvas_w) {
                break;
            }
            const size_t idx = row_off + static_cast<size_t>(px);
            const Color32& raw_src = src_data[idx];
            if (raw_src.a == 0) {
                continue;
            }
            if (clipped_to_dst && (!dst_data || dst_data[idx].a == 0)) {
                continue;
            }
            if (!dst_tile) {
                dst_tile = dst_layer.Grid().GetOrCreateTile(tx, ty);
                dst_data = dst_tile->Data();
            }
            const Color32 src_col = has_layer_color
                ? ApplyLayerColor(raw_src, layer_color, sub_color)
                : raw_src;
            Color32 under = dst_data[idx];
            const uint8_t base_alpha = under.a;
            if (clipped_to_dst) {
                under.a = kOpaqueAlpha;
            }
            Color32 merged = BlendMath::BlendAt(under, src_col, src_mode, src_opacity, static_cast<uint32_t>(idx));
            if (clipped_to_dst) {
                merged.a = base_alpha;
            }
            dst_data[idx] = merged;
            modified = true;
        }
    }

    if (modified && dst_tile) {
        dst_tile->MarkDirty();
    }
}

} // namespace Draw
