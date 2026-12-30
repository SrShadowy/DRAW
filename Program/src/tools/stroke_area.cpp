#include "stroke_area.hpp"
#include "bucket_detect.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <optional>
#include <utility>

namespace Draw {

namespace {

constexpr Color32 kInsideArea(255, 255, 255, 255);

struct PixelPos {
    int32_t x = 0;
    int32_t y = 0;
};

// O pixel transparente mais próximo de `start` no disco de raio `reach`; sem nenhum, o próprio `start`
// (referência sem fundo transparente, como um desenho escaneado: vale a cor de onde começou).
[[nodiscard]] PixelPos NearestEmptyPixel(BucketDetectionSource& source, const FillBounds& bounds, PixelPos start,
                                         int32_t reach) {
    const auto is_empty = [&source](int32_t x, int32_t y) {
        return WithinTolerance(source.Pixel(x, y), Color32::Transparent(), kDefaultBucketTolerance);
    };
    if (is_empty(start.x, start.y)) {
        return start;
    }
    PixelPos best = start;
    int64_t best_distance = static_cast<int64_t>(reach) * reach + 1;
    for (int32_t y = std::max(bounds.min_y, start.y - reach); y <= std::min(bounds.max_y, start.y + reach); ++y) {
        const int64_t dy = y - start.y;
        for (int32_t x = std::max(bounds.min_x, start.x - reach); x <= std::min(bounds.max_x, start.x + reach); ++x) {
            const int64_t dx = x - start.x;
            const int64_t distance = dx * dx + dy * dy;
            if (distance < best_distance && is_empty(x, y)) {
                best = {x, y};
                best_distance = distance;
            }
        }
    }
    return best;
}

// Cresce a região só por cima da linha: pixel com a cor `target` é a área vizinha, e fica de fora.
// Cresce por trechos, e não com MorphFillMask, que visita cada pixel da caixa: a área de fora do desenho é
// quase a folha toda.
[[nodiscard]] FillMask GrowUnderLine(BucketDetectionSource& source, const FillMask& region, Color32 target) {
    FillMask grown = region;
    const RectI region_box = region.SetBounds();
    for (int32_t y = region_box.y0; y < region_box.y1; ++y) {
        int32_t run_x0 = 0;
        int32_t run_x1 = 0;
        for (int32_t from = region_box.x0; region.NextRun(y, from, region_box.x1, run_x0, run_x1); from = run_x1 + 1) {
            for (int32_t dy = -kStrokeAreaUnderLinePx; dy <= kStrokeAreaUnderLinePx; ++dy) {
                const int32_t reach = kStrokeAreaUnderLinePx - std::abs(dy);
                grown.SetSpan(run_x0 - reach, run_x1 + reach, y + dy);
            }
        }
    }
    const RectI box = grown.SetBounds();
    for (int32_t y = box.y0; y < box.y1; ++y) {
        int32_t run_x0 = 0;
        int32_t run_x1 = 0;
        for (int32_t from = box.x0; grown.NextRun(y, from, box.x1, run_x0, run_x1); from = run_x1 + 1) {
            for (int32_t x = run_x0; x <= run_x1; ++x) {
                int32_t inside_x0 = 0;
                int32_t inside_x1 = 0;
                if (region.NextRun(y, x, run_x1 + 1, inside_x0, inside_x1) && inside_x0 == x) {
                    x = inside_x1;   // trecho que já era da região
                    continue;
                }
                if (WithinTolerance(source.Pixel(x, y), target, kDefaultBucketTolerance)) {
                    grown.ResetInside(x, y);
                }
            }
        }
    }
    return grown;
}

// A seleção do usuário num ladrilho, sem procurar o ladrilho a cada pixel.
class UserSelectionTile {
public:
    UserSelectionTile(const Selection& selection, int32_t tx, int32_t ty)
        : selection_(selection),
          tile_(selection.Kind() == SelectionKind::Mask ? selection.MaskGrid().GetTile(tx, ty) : nullptr) {}

    [[nodiscard]] bool Allows(int32_t x, int32_t y) const noexcept {
        if (!selection_.HasSelection()) {
            return true;
        }
        if (!selection_.Bounds().Contains(x, y)) {
            return false;
        }
        return selection_.Kind() == SelectionKind::Rect || (tile_ && tile_->Data()[LocalIndex(x, y)].a > 0);
    }

    [[nodiscard]] static size_t LocalIndex(int32_t x, int32_t y) noexcept {
        return static_cast<size_t>(y & Tile::COORD_MASK) * Tile::SIZE + static_cast<size_t>(x & Tile::COORD_MASK);
    }

private:
    const Selection& selection_;
    const Tile* tile_;
};

[[nodiscard]] bool CoversTile(const FillMask& area, const RectI& tile) noexcept {
    for (int32_t y = tile.y0; y < tile.y1; ++y) {
        int32_t run_x0 = 0;
        int32_t run_x1 = 0;
        if (!area.NextRun(y, tile.x0, tile.x1, run_x0, run_x1) || run_x0 != tile.x0 || run_x1 != tile.x1 - 1) {
            return false;
        }
    }
    return true;
}

// Os ladrilhos inteiros dentro da área são UM só, dividido: numa folha grande quase todos são assim, e
// cada um próprio custaria 256 KB.
[[nodiscard]] Selection ToSelection(const FillMask& area, const Selection& user) {
    SparseGrid grid;
    TilePtr whole;
    const RectI box = area.SetBounds();
    for (int32_t ty = box.y0 / Tile::SIZE; ty <= (box.y1 - 1) / Tile::SIZE; ++ty) {
        for (int32_t tx = box.x0 / Tile::SIZE; tx <= (box.x1 - 1) / Tile::SIZE; ++tx) {
            const RectI tile_box(tx * Tile::SIZE, ty * Tile::SIZE, (tx + 1) * Tile::SIZE, (ty + 1) * Tile::SIZE);
            if (!user.HasSelection() && CoversTile(area, tile_box)) {
                if (!whole) {
                    whole = std::make_shared<Tile>();
                    std::fill_n(whole->Data(), Tile::PIXEL_COUNT, kInsideArea);
                }
                grid.SetTile(tx, ty, whole);
                continue;
            }
            const UserSelectionTile allowed(user, tx, ty);
            Tile* tile = nullptr;
            for (int32_t y = std::max(box.y0, tile_box.y0); y < std::min(box.y1, tile_box.y1); ++y) {
                int32_t run_x0 = 0;
                int32_t run_x1 = 0;
                for (int32_t from = tile_box.x0; area.NextRun(y, from, tile_box.x1, run_x0, run_x1); from = run_x1 + 1) {
                    for (int32_t x = run_x0; x <= run_x1; ++x) {
                        if (!allowed.Allows(x, y)) {
                            continue;
                        }
                        if (!tile) {
                            tile = grid.GetOrCreateTile(tx, ty);
                        }
                        tile->Data()[UserSelectionTile::LocalIndex(x, y)] = kInsideArea;
                    }
                }
            }
        }
    }
    // Com a caixa da área e nenhum ladrilho (a seleção do usuário não a toca), nada está selecionado: o
    // traço não muda nada, em vez de ficar livre.
    Selection selection;
    selection.SelectMask(std::move(grid), box);
    return selection;
}

} // namespace

bool HasStrokeAreaLines(const Canvas& canvas) noexcept {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->IsReference() && layer->IsVisible() && layer->Type() != LayerType::Folder) {
            return true;
        }
    }
    return false;
}

bool BuildStrokeArea(const Canvas& canvas, const Layer& target, Vec2 start, double reach_px,
                     int32_t gap_px, Selection& out) {
    if (canvas.Width() <= 0 || canvas.Height() <= 0 || !HasStrokeAreaLines(canvas)) {
        return false;
    }
    BucketSettings options;
    options.source = BucketSource::ReferenceLayers;
    options.gap_close_px = gap_px;
    BucketDetectionSource source(canvas, options.source);
    const Selection everywhere;
    const FillBounds bounds = ComputeFillBounds(canvas, everywhere);
    // Traço que começa fora da folha entra pela beirada mais próxima.
    const PixelPos inside{std::clamp(static_cast<int32_t>(std::floor(start.x)), bounds.min_x, bounds.max_x),
                          std::clamp(static_cast<int32_t>(std::floor(start.y)), bounds.min_y, bounds.max_y)};
    const PixelPos seed = NearestEmptyPixel(source, bounds, inside, static_cast<int32_t>(std::ceil(reach_px)));
    const std::optional<FillMask> region =
        DetectConnected(source, everywhere, bounds, options, seed.x, seed.y, std::nullopt);
    if (!region || region->IsEmpty()) {
        return false;
    }
    const Selection& user = canvas.GetSelection();
    out = target.IsReference() ? ToSelection(*region, user)
                               : ToSelection(GrowUnderLine(source, *region, source.Pixel(seed.x, seed.y)), user);
    return true;
}

} // namespace Draw
