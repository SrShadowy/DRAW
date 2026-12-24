#include "bucket_tool.hpp"
#include "write_target.hpp"
#include "bucket_detect.hpp"
#include "bucket_fill_mask.hpp"
#include "bucket_fill_writer.hpp"
#include "bucket_source.hpp"
#include "polygon_coverage.hpp"
#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

namespace Draw {

namespace {

constexpr size_t kMinLassoPoints = 3;

// Camada onde o balde pode escrever (visível, desbloqueada, raster), ou nullptr.
Layer* PaintableLayer(Canvas& canvas) noexcept {
    Layer* layer = canvas.ActiveLayer();
    if (!layer || !layer->IsVisible() || layer->IsLocked() || layer->IsLinework() || !layer->TakesPaint()) {
        return nullptr;
    }
    return layer;
}

// Seleção → máscara sobre `extent`, lendo a máscara da seleção por tile (nunca pixel a pixel na tabela).
FillMask MaskFromSelection(const Selection& sel, const RectI& extent) {
    FillMask mask(extent.x0, extent.y0, extent.x1 - extent.x0, extent.y1 - extent.y0);
    const RectI& b = sel.Bounds();
    if (sel.Kind() == SelectionKind::Rect) {
        for (int32_t y = b.y0; y < b.y1; ++y) {
            mask.SetSpan(b.x0, b.x1 - 1, y);
        }
        return mask;
    }
    sel.MaskGrid().ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& tile) {
        const Color32* data = tile.Data();
        for (int32_t ly = 0; ly < Tile::SIZE; ++ly) {
            for (int32_t lx = 0; lx < Tile::SIZE; ++lx) {
                if (data[static_cast<size_t>(ly) * Tile::SIZE + static_cast<size_t>(lx)].a > 0) {
                    mask.Set(tx * Tile::SIZE + lx, ty * Tile::SIZE + ly);
                }
            }
        }
    });
    return mask;
}

} // namespace

RectI BucketTool::Fill(Canvas& canvas,
                       int32_t start_x,
                       int32_t start_y,
                       Color32 fill_color,
                       int tolerance,
                       std::unordered_map<uint64_t, TilePtr>* out_old_tiles) {
    BucketSettings options;
    options.tolerance = tolerance;
    return Fill(canvas, start_x, start_y, fill_color, options, out_old_tiles);
}

RectI BucketTool::Fill(Canvas& canvas,
                       int32_t start_x,
                       int32_t start_y,
                       Color32 fill_color,
                       const BucketSettings& options,
                       std::unordered_map<uint64_t, TilePtr>* out_old_tiles,
                       FillMask* out_region) {
    Layer* layer = PaintableLayer(canvas);
    if (!layer) {
        return RectI();
    }
    const WriteTarget target = WriteTarget::Of(*layer);

    if (start_x < 0 || start_x >= canvas.Width() || start_y < 0 || start_y >= canvas.Height()) {
        return RectI();
    }

    const Selection& sel = canvas.GetSelection();
    if (sel.HasSelection() && !sel.IsSelected(start_x, start_y)) {
        return RectI();
    }

    BucketSettings opts = options;
    UserSettingsBucketIO::Sanitize(opts);

    const FillBounds bounds = ComputeFillBounds(canvas, sel);
    if (bounds.width <= 0 || bounds.max_y < bounds.min_y) {
        return RectI();
    }

    // A origem (e a composição que ela guarda) só vive durante a detecção: liberada antes de escrever.
    std::optional<FillMask> mask;
    {
        BucketDetectionSource source(canvas, opts.source);
        // A região sai do desenho também quando se pinta na máscara; "já está desta cor" só vale nos pixels.
        mask = DetectConnected(source, sel, bounds, opts, start_x, start_y,
                               target.is_mask ? std::nullopt : std::optional<Color32>(fill_color));
    }
    if (!mask) {
        return RectI();
    }

    const FillMask region = MorphFillMask(*mask, opts.expand_px);
    const RectI dirty = WriteBucketRegion(target.grid, sel, region, target.Ink(fill_color), opts.antialias,
                                          target.lock_alpha, opts.expand_px > 0, out_old_tiles);
    if (out_region) {
        *out_region = region;
    }
    return dirty;
}

RectI BucketTool::FillLasso(Canvas& canvas, const std::vector<Vec2>& lasso, Color32 fill_color,
                            const BucketSettings& options, std::unordered_map<uint64_t, TilePtr>* out_old_tiles) {
    Layer* layer = PaintableLayer(canvas);
    if (!layer || lasso.size() < kMinLassoPoints) {
        return RectI();
    }
    const WriteTarget target = WriteTarget::Of(*layer);
    BucketSettings opts = options;
    UserSettingsBucketIO::Sanitize(opts);
    // Fechar vãos só vale no laço com "Fechar formas abertas" ligado (as áreas vedadas de uma vez só).
    const bool closes_gaps = opts.lasso_close_gaps && opts.gap_close_px > 0;
    if (!closes_gaps) {
        opts.gap_close_px = 0;
    }

    Selection shape;
    shape.SelectPolygon(lasso, canvas.Width(), canvas.Height());
    if (!shape.HasSelection()) {
        return RectI();
    }
    // Caixa do laço + 1 px (+ o que expandir alcança): uma área que sai do laço passa por um pixel de
    // fora dentro desta caixa, então detectar só nela basta para saber se a área cabe no laço.
    const Selection& sel = canvas.GetSelection();
    const FillBounds limits = ComputeFillBounds(canvas, sel);
    const int32_t margin = 1 + std::max(0, opts.expand_px) + (closes_gaps ? opts.gap_close_px : 0);
    FillBounds bounds;
    bounds.min_x = std::max(limits.min_x, shape.Bounds().x0 - margin);
    bounds.max_x = std::min(limits.max_x, shape.Bounds().x1 - 1 + margin);
    bounds.min_y = std::max(limits.min_y, shape.Bounds().y0 - margin);
    bounds.max_y = std::min(limits.max_y, shape.Bounds().y1 - 1 + margin);
    bounds.width = bounds.max_x - bounds.min_x + 1;
    if (bounds.width <= 0 || bounds.max_y < bounds.min_y) {
        return RectI();
    }
    const RectI extent(bounds.min_x, bounds.min_y, bounds.max_x + 1, bounds.max_y + 1);
    const FillMask inside = MaskFromSelection(shape, extent);
    FillMask seeds = inside;
    if (sel.HasSelection()) {
        seeds.IntersectWith(MaskFromSelection(sel, extent));
    }

    FillMask visited(extent.x0, extent.y0, extent.x1 - extent.x0, extent.y1 - extent.y0);
    FillMask paint(extent.x0, extent.y0, extent.x1 - extent.x0, extent.y1 - extent.y0);
    {
        BucketDetectionSource source(canvas, opts.source);
        // Cor dos "espaços": a do ponto onde o laço começou. Áreas de outra cor (as linhas) ficam de fora.
        const int32_t ref_x = static_cast<int32_t>(lasso.front().x);
        const int32_t ref_y = static_cast<int32_t>(lasso.front().y);
        const bool ref_inside = (ref_x >= 0 && ref_y >= 0 && ref_x < canvas.Width() && ref_y < canvas.Height());
        const Color32 space_color = ref_inside ? source.Pixel(ref_x, ref_y) : Color32::Transparent();
        if (closes_gaps) {
            // A área vedada decide se cabe no laço; a devolvida até a linha só pinta o que está dentro
            // dele (a parte que entra pela abertura vedada, perto da borda do laço, fica de fora).
            ForEachSealedRegion(source, sel, bounds, opts, space_color, seeds,
                                [&](const FillMask& sealed_region, const FillMask& region) {
                                    if (sealed_region.ContainedIn(inside)) {
                                        FillMask clipped = region;
                                        clipped.IntersectWith(inside);
                                        paint.UnionWith(clipped);
                                    }
                                });
        }
        const RectI& box = seeds.SetBounds();
        for (int32_t y = box.y0; !closes_gaps && y < box.y1; ++y) {
            int32_t run_x0 = 0;
            int32_t run_x1 = 0;
            for (int32_t x = box.x0; seeds.NextRun(y, x, box.x1, run_x0, run_x1); x = run_x1 + 1) {
                for (int32_t sx = run_x0; sx <= run_x1; ++sx) {
                    if (visited.TestInside(sx, y)) {
                        continue;
                    }
                    const std::optional<FillMask> region =
                        DetectConnected(source, sel, bounds, opts, sx, y, std::nullopt);
                    visited.UnionWith(*region);
                    const bool is_space = WithinTolerance(source.Pixel(sx, y), space_color, opts.tolerance);
                    if (is_space && region->ContainedIn(inside)) {
                        paint.UnionWith(*region);
                    }
                }
            }
        }
    }
    const FillMask region = MorphFillMask(paint, opts.expand_px);
    return WriteBucketRegion(target.grid, sel, region, target.Ink(fill_color), opts.antialias,
                             target.lock_alpha, opts.expand_px > 0, out_old_tiles);
}

RectI BucketTool::FillShape(Canvas& canvas, const std::vector<Vec2>& outline, Color32 fill_color,
                            bool antialias, std::unordered_map<uint64_t, TilePtr>* out_old_tiles) {
    Layer* layer = PaintableLayer(canvas);
    if (!layer || outline.size() < kMinLassoPoints) {
        return RectI();
    }
    const WriteTarget target = WriteTarget::Of(*layer);
    const Selection& sel = canvas.GetSelection();
    const bool lock_alpha = target.lock_alpha;
    if (antialias) {
        const PolygonCoverage coverage(outline, RectI(0, 0, canvas.Width(), canvas.Height()));
        const auto row = [&coverage](int32_t y, std::vector<uint8_t>& out) { coverage.Row(y, out); };
        return WriteBucketCoverage(target.grid, sel, coverage.Bounds(), row, target.Ink(fill_color), lock_alpha,
                                   out_old_tiles);
    }
    Selection shape;
    shape.SelectPolygon(outline, canvas.Width(), canvas.Height());
    if (!shape.HasSelection()) {
        return RectI();
    }
    FillMask region = MaskFromSelection(shape, shape.Bounds());
    if (sel.HasSelection()) {
        region.IntersectWith(MaskFromSelection(sel, shape.Bounds()));
    }
    return WriteBucketRegion(target.grid, sel, region, target.Ink(fill_color), /*antialias=*/false, lock_alpha,
                             /*grew=*/false, out_old_tiles);
}

FillMask BucketTool::DetectRegion(const Canvas& canvas, int32_t start_x, int32_t start_y,
                                  const BucketSettings& options) {
    if (start_x < 0 || start_x >= canvas.Width() || start_y < 0 || start_y >= canvas.Height()) {
        return FillMask();
    }
    BucketSettings opts = options;
    UserSettingsBucketIO::Sanitize(opts);
    // Camada atual oculta: nada a detectar (as outras origens não dependem dela).
    const Layer* layer = canvas.ActiveLayer();
    const bool own_layer = (BucketDetectionSource::Resolve(canvas, opts.source) == BucketSource::CurrentLayer);
    if (own_layer && (!layer || !layer->IsVisible())) {
        return FillMask();
    }
    const Selection no_selection;
    const FillBounds bounds = ComputeFillBounds(canvas, no_selection);
    BucketDetectionSource source(canvas, opts.source);
    const std::optional<FillMask> mask =
        DetectConnected(source, no_selection, bounds, opts, start_x, start_y, std::nullopt);
    return mask ? MorphFillMask(*mask, opts.expand_px) : FillMask();
}

} // namespace Draw
