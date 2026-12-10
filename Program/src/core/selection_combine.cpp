#include "selection.hpp"
#include <algorithm>

namespace Draw {

namespace {

constexpr Color32 kSelectedMaskPixel(255, 255, 255, 255);

RectI UnionBounds(const RectI& a, const RectI& b) noexcept {
    return RectI(std::min(a.x0, b.x0),
                 std::min(a.y0, b.y0),
                 std::max(a.x1, b.x1),
                 std::max(a.y1, b.y1));
}

const Color32* ResolveMaskTile(const Selection& sel, int32_t tx, int32_t ty) noexcept {
    if (sel.Kind() != SelectionKind::Mask) {
        return nullptr;
    }
    const Tile* tile = sel.MaskGrid().GetTile(tx, ty);
    return tile ? tile->Data() : nullptr;
}

bool CoversPixel(const Selection& sel, const Color32* mask_tile, int32_t x, int32_t y, size_t idx) noexcept {
    if (!sel.Bounds().Contains(x, y)) {
        return false;
    }
    if (sel.Kind() == SelectionKind::Rect) {
        return true;
    }
    return mask_tile && mask_tile[idx].a > 0;
}

// Estado de uma combinação: lê base + stroke e escreve a máscara resultante, um ladrilho por vez.
struct MaskCombiner {
    const Selection& base;
    const Selection& stroke;
    bool subtract = false;
    RectI region;
    SparseGrid result;
    RectI result_bounds;

    void CombineTile(int32_t tx, int32_t ty) {
        const int32_t tile_left = tx * Tile::SIZE;
        const int32_t tile_top = ty * Tile::SIZE;
        const int32_t x_start = std::max(region.x0, tile_left);
        const int32_t x_end = std::min(region.x1, tile_left + Tile::SIZE);
        const int32_t y_start = std::max(region.y0, tile_top);
        const int32_t y_end = std::min(region.y1, tile_top + Tile::SIZE);

        const Color32* base_mask = ResolveMaskTile(base, tx, ty);
        const Color32* stroke_mask = ResolveMaskTile(stroke, tx, ty);
        Tile* out = nullptr;

        for (int32_t y = y_start; y < y_end; ++y) {
            const size_t row_off = static_cast<size_t>(y - tile_top) * Tile::SIZE;
            for (int32_t x = x_start; x < x_end; ++x) {
                const size_t idx = row_off + static_cast<size_t>(x - tile_left);
                if (!IsSelectedAfterCombine(base_mask, stroke_mask, x, y, idx)) {
                    continue;
                }
                if (!out) {
                    out = result.GetOrCreateTile(tx, ty);
                }
                out->Data()[idx] = kSelectedMaskPixel;
                result_bounds.ExpandToInclude(x, y);
            }
        }
        if (out) {
            out->MarkDirty();
        }
    }

    bool IsSelectedAfterCombine(const Color32* base_mask,
                                const Color32* stroke_mask,
                                int32_t x,
                                int32_t y,
                                size_t idx) const noexcept {
        const bool in_base = CoversPixel(base, base_mask, x, y, idx);
        const bool in_stroke = CoversPixel(stroke, stroke_mask, x, y, idx);
        return subtract ? (in_base && !in_stroke) : (in_base || in_stroke);
    }
};

} // namespace

void Selection::Combine(const Selection& stroke, SelectionCombineMode mode, int32_t canvas_w, int32_t canvas_h) {
    if (mode == SelectionCombineMode::Replace) {
        *this = stroke;
        return;
    }
    if (!stroke.HasSelection()) {
        return;
    }
    if (!HasSelection()) {
        if (mode == SelectionCombineMode::Add) {
            *this = stroke;
        }
        return;
    }

    const bool subtract = (mode == SelectionCombineMode::Subtract);
    const RectI candidate = subtract ? bounds_ : UnionBounds(bounds_, stroke.Bounds());
    const RectI region = candidate.Intersected(RectI(0, 0, canvas_w, canvas_h));
    if (region.IsEmpty()) {
        Clear();
        return;
    }

    MaskCombiner combiner{*this, stroke, subtract, region, SparseGrid{}, RectI{}};
    for (int32_t ty = region.y0 / Tile::SIZE; ty <= (region.y1 - 1) / Tile::SIZE; ++ty) {
        for (int32_t tx = region.x0 / Tile::SIZE; tx <= (region.x1 - 1) / Tile::SIZE; ++tx) {
            combiner.CombineTile(tx, ty);
        }
    }

    if (combiner.result_bounds.IsEmpty()) {
        Clear();
        return;
    }
    mask_grid_ = std::move(combiner.result);
    bounds_ = combiner.result_bounds;
    kind_ = SelectionKind::Mask;
    Touch();
}

} // namespace Draw
