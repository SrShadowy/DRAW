#include "selection_tool.hpp"
#include "write_target.hpp"
#include "bucket_tool.hpp"
#include "../core/selection/selection_stroke.hpp"
#include "../core/base/tool_category.hpp"
#include <algorithm>


namespace Draw {

namespace {

// Caneta/borracha de seleção: ponto novo só entra no caminho se andou ao menos 1 px (ao quadrado).
constexpr double kMinBrushPointGapSquared = 1;

RectI ApplySelectionPixelWrite(const Canvas& canvas,
                               SparseGrid& grid,
                               const RectI& bounds,
                               Color32 write_color,
                               bool create_missing_tiles,
                               std::unordered_map<uint64_t, TilePtr>* out_old_tiles) {
    const int32_t x0 = std::clamp(bounds.x0, 0, canvas.Width());
    const int32_t y0 = std::clamp(bounds.y0, 0, canvas.Height());
    const int32_t x1 = std::clamp(bounds.x1, 0, canvas.Width());
    const int32_t y1 = std::clamp(bounds.y1, 0, canvas.Height());

    const int32_t min_tx = x0 / Tile::SIZE;
    const int32_t max_tx = (x1 > 0 ? (x1 - 1) / Tile::SIZE : 0);
    const int32_t min_ty = y0 / Tile::SIZE;
    const int32_t max_ty = (y1 > 0 ? (y1 - 1) / Tile::SIZE : 0);
    const Selection& sel = canvas.GetSelection();

    for (int32_t ty = min_ty; ty <= max_ty; ++ty) {
        const int32_t tile_top = ty * Tile::SIZE;
        const int32_t start_y = std::max(y0, tile_top);
        const int32_t end_y = std::min(y1 - 1, tile_top + Tile::SIZE - 1);

        for (int32_t tx = min_tx; tx <= max_tx; ++tx) {
            const int32_t tile_left = tx * Tile::SIZE;
            const int32_t start_x = std::max(x0, tile_left);
            const int32_t end_x = std::min(x1 - 1, tile_left + Tile::SIZE - 1);

            Tile* existing = grid.GetTile(tx, ty);
            if (!create_missing_tiles && !existing) {
                continue;
            }

            if (out_old_tiles) {
                const uint64_t k = SparseGrid::MakeKey(tx, ty);
                if (out_old_tiles->find(k) == out_old_tiles->end()) {
                    (*out_old_tiles)[k] = existing ? std::make_shared<Tile>(*existing) : nullptr;
                }
            }

            Tile* tile = create_missing_tiles ? grid.GetOrCreateTile(tx, ty) : existing;
            Color32* data = tile->Data();

            for (int32_t y = start_y; y <= end_y; ++y) {
                const size_t row_off = static_cast<size_t>(y - tile_top) * Tile::SIZE;
                for (int32_t x = start_x; x <= end_x; ++x) {
                    if (sel.IsSelected(x, y)) {
                        data[row_off + (x - tile_left)] = write_color;
                    }
                }
            }
            tile->MarkDirty();
        }
    }

    return RectI(x0, y0, x1, y1);
}

// Máscara da varinha → grade da seleção: pixel selecionado = branco opaco; tile só onde há pixel.
Selection SelectionFromMask(const FillMask& region) {
    Selection shape;
    if (region.IsEmpty()) {
        return shape;
    }
    SparseGrid grid;
    const RectI& box = region.SetBounds();
    const Color32 selected(255, 255, 255, 255);
    for (int32_t y = box.y0; y < box.y1; ++y) {
        int32_t run_x0 = 0;
        int32_t run_x1 = 0;
        for (int32_t x = box.x0; region.NextRun(y, x, box.x1, run_x0, run_x1); x = run_x1 + 1) {
            for (int32_t rx = run_x0; rx <= run_x1;) {
                Tile* tile = grid.GetOrCreateTile(rx >> 8, y >> 8);
                const int32_t lx = rx & Tile::COORD_MASK;
                const int32_t count = std::min(run_x1 - rx + 1, Tile::SIZE - lx);
                std::fill_n(tile->Data() + static_cast<size_t>(y & Tile::COORD_MASK) * Tile::SIZE + lx, count, selected);
                rx += count;
            }
        }
    }
    shape.SelectMask(std::move(grid), box);
    return shape;
}

} // namespace

void SelectionTool::Begin(ToolId tool_id, Vec2 c_pos, Canvas& canvas, int tolerance, SelectionCombineMode mode) {
    BucketSettings options;
    options.tolerance = tolerance;
    Begin(tool_id, c_pos, canvas, options, mode);
}

void SelectionTool::Begin(ToolId tool_id, Vec2 c_pos, Canvas& canvas, const BucketSettings& wand_options,
                          SelectionCombineMode mode) {
    before_selection_ = canvas.GetSelection().SharedSnapshot();
    start_pos_ = c_pos;
    current_pos_ = c_pos;
    is_active_ = true;
    combine_mode_ = mode;

    if (tool_id == ToolId::SelectLasso) {
        lasso_points_.clear();
        lasso_points_.push_back(c_pos);
    } else if (IsSelectionBrushTool(tool_id)) {
        // O traço nunca substitui a seleção: a borracha tira; a caneta soma, salvo com a tecla de tirar.
        const bool subtracts = (tool_id == ToolId::SelectEraser) || (mode == SelectionCombineMode::Subtract);
        combine_mode_ = subtracts ? SelectionCombineMode::Subtract : SelectionCombineMode::Add;
        brush_points_.clear();
        brush_points_.push_back(c_pos);
    } else if (tool_id == ToolId::SelectWand) {
        is_active_ = false;
        Selection shape = SelectionFromMask(BucketTool::DetectRegion(
            canvas, static_cast<int32_t>(c_pos.x), static_cast<int32_t>(c_pos.y), wand_options));
        // Em camada visível a varinha sempre pega ao menos o pixel clicado; vazio = clique inválido
        // (camada invisível ou fora do canvas), e aí a seleção atual é mantida em qualquer modo.
        if (!shape.HasSelection()) {
            return;
        }
        ApplyShape(canvas, std::move(shape));
    }
}

void SelectionTool::ApplyShape(Canvas& canvas, Selection&& shape) const {
    if (combine_mode_ == SelectionCombineMode::Replace) {
        canvas.GetSelection() = std::move(shape);
        return;
    }
    canvas.GetSelection().Combine(shape, combine_mode_, canvas.Width(), canvas.Height());
}

void SelectionTool::Update(ToolId tool_id, Vec2 c_pos) {
    if (!is_active_) {
        return;
    }
    current_pos_ = c_pos;

    if (tool_id == ToolId::SelectLasso && !lasso_points_.empty()) {
        const double dx = c_pos.x - lasso_points_.back().x;
        const double dy = c_pos.y - lasso_points_.back().y;
        if (dx * dx + dy * dy >= 4.0) {
            lasso_points_.push_back(c_pos);
        }
    }
    if (IsSelectionBrushTool(tool_id) && !brush_points_.empty()) {
        const double dx = c_pos.x - brush_points_.back().x;
        const double dy = c_pos.y - brush_points_.back().y;
        if (dx * dx + dy * dy >= kMinBrushPointGapSquared) {
            brush_points_.push_back(c_pos);
        }
    }
}

void SelectionTool::End(ToolId tool_id, Vec2 c_pos, Canvas& canvas) {
    if (!is_active_) {
        return;
    }
    current_pos_ = c_pos;
    is_active_ = false;

    if (tool_id == ToolId::SelectRect) {
        Selection shape;
        shape.SelectRect(RectI::FromPoints(start_pos_, current_pos_));
        ApplyShape(canvas, std::move(shape));
    } else if (tool_id == ToolId::SelectLasso) {
        lasso_points_.push_back(c_pos);
        if (lasso_points_.size() >= kMinLassoPoints) {
            Selection shape;
            shape.SelectPolygon(lasso_points_, canvas.Width(), canvas.Height());
            ApplyShape(canvas, std::move(shape));
        }
        lasso_points_.clear();
    } else if (IsSelectionBrushTool(tool_id)) {
        brush_points_.push_back(c_pos);
        Selection shape = SelectionFromStroke(brush_points_, brush_diameter_, canvas.Width(), canvas.Height());
        brush_points_.clear();
        if (shape.HasSelection()) {
            ApplyShape(canvas, std::move(shape));
        }
    }
}

void SelectionTool::Clear() noexcept {
    is_active_ = false;
    before_selection_ = Selection();
    lasso_points_.clear();
    brush_points_.clear();
}

RectI SelectionTool::ClearSelectedPixels(Canvas& canvas,
                                         std::unordered_map<uint64_t, TilePtr>* out_old_tiles) {
    Layer* layer = canvas.ActiveLayer();
    if (!layer || !layer->IsVisible() || layer->IsLocked() || layer->Type() == LayerType::Folder ||
        layer->IsLinework()) {
        return RectI();
    }

    SparseGrid& grid = WriteTarget::Of(*layer).grid;
    const Selection& sel = canvas.GetSelection();
    if (!sel.HasSelection()) {
        if (out_old_tiles) {
            grid.ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& tile) {
                const uint64_t k = SparseGrid::MakeKey(tx, ty);
                (*out_old_tiles)[k] = std::make_shared<Tile>(tile);
            });
        }
        grid.Clear();
        return RectI(0, 0, canvas.Width(), canvas.Height());
    }

    const RectI dirty = ApplySelectionPixelWrite(
        canvas, grid, sel.Bounds(), Color32::Transparent(), /*create_missing_tiles=*/false, out_old_tiles);
    grid.PruneEmptyTiles();
    return dirty;
}

RectI SelectionTool::FillSelection(Canvas& canvas,
                                   Color32 color,
                                   std::unordered_map<uint64_t, TilePtr>* out_old_tiles) {
    Layer* layer = canvas.ActiveLayer();
    if (!layer || !layer->IsVisible() || layer->IsLocked() || layer->Type() == LayerType::Folder ||
        layer->IsLinework()) {
        return RectI();
    }

    const Selection& sel = canvas.GetSelection();
    const RectI bounds = sel.HasSelection() ? sel.Bounds() : RectI(0, 0, canvas.Width(), canvas.Height());
    const WriteTarget target = WriteTarget::Of(*layer);
    return ApplySelectionPixelWrite(canvas, target.grid, bounds, target.Ink(color), /*create_missing_tiles=*/true,
                                    out_old_tiles);
}

} // namespace Draw
