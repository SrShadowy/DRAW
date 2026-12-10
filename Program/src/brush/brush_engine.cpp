#include "brush_engine.hpp"
#include "brush_ink_dynamics.hpp"
#include "brush_tile_stamper.hpp"
#include "../core/logger.hpp"
#include "../core/types.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// Taxas do dedo normalizadas por DISTANCIA: `persistence` (retencao do patch) e `dab_alpha`
// (deposito) valem por comprimento de referencia, nao por dab. Assim o sub-passo de 2 px apenas
// refina o mesmo traco: mesma forma de degrade, sem as copias-fantasma do passo largo.
constexpr double kSmudgeMaxStepDiameterRatio = 0.025;

[[nodiscard]] double SmudgeMaxStepForDiameter(double diameter) noexcept {
    return std::max(kSmudgeMaxStepPx, diameter * kSmudgeMaxStepDiameterRatio);
}

double SmudgeStepFraction(double step, double diameter) noexcept {
    return step / std::max(kSmudgeMaxStepPx, diameter * kSmudgeReferenceStep);
}

RectI ComputeClampedDabBounds(Vec2 pos, double r_outer, bool has_custom_tip, int32_t w, int32_t h) noexcept {
    // Se temos ponta customizada com rotação, cobrimos até a diagonal
    const double bound_radius = has_custom_tip ? (r_outer * 1.41421356) : r_outer;
    const int32_t min_x = std::max(0, static_cast<int32_t>(std::floor(pos.x - bound_radius)));
    const int32_t max_x = std::min(w - 1, static_cast<int32_t>(std::ceil(pos.x + bound_radius)));
    const int32_t min_y = std::max(0, static_cast<int32_t>(std::floor(pos.y - bound_radius)));
    const int32_t max_y = std::min(h - 1, static_cast<int32_t>(std::ceil(pos.y + bound_radius)));
    return RectI(min_x, min_y, max_x, max_y);
}

// Parte do carimbo que cai no ladrilho, em pixels do canvas (x1/y1 exclusivos). `dab_bounds` tem os
// extremos inclusivos, como sai de ComputeClampedDabBounds; nenhum carimbo escreve fora dele.
RectI DabRectInTile(const RectI& dab_bounds, int32_t tile_left, int32_t tile_top) noexcept {
    return RectI(std::max(dab_bounds.x0, tile_left),
                 std::max(dab_bounds.y0, tile_top),
                 std::min(dab_bounds.x1 + 1, tile_left + Tile::SIZE),
                 std::min(dab_bounds.y1 + 1, tile_top + Tile::SIZE));
}

void AccumulateDirtyTiles(const std::vector<std::pair<int32_t, int32_t>>& modified_tiles,
                          const RectI& dab_bounds,
                          std::vector<std::pair<int32_t, int32_t>>& last_dirty_tiles,
                          std::vector<RectI>& last_dirty_tile_rects,
                          RectI& last_dirty_rect) {
    if (modified_tiles.empty()) {
        return;
    }
    const bool was_empty = last_dirty_tiles.empty();
    if (was_empty) {
        last_dirty_tiles.reserve(modified_tiles.size());
        last_dirty_tile_rects.reserve(modified_tiles.size());
    }
    for (const auto& tpos : modified_tiles) {
        const int32_t tile_left = tpos.first * Tile::SIZE;
        const int32_t tile_top = tpos.second * Tile::SIZE;
        const RectI dab_rect = DabRectInTile(dab_bounds, tile_left, tile_top);
        const auto known = was_empty
            ? last_dirty_tiles.end()
            : std::find(last_dirty_tiles.begin(), last_dirty_tiles.end(), tpos);
        if (known == last_dirty_tiles.end()) {
            last_dirty_tiles.push_back(tpos);
            last_dirty_tile_rects.push_back(dab_rect);
        } else {
            RectI& rect = last_dirty_tile_rects[static_cast<size_t>(known - last_dirty_tiles.begin())];
            rect.ExpandToInclude(dab_rect.x0, dab_rect.y0);
            rect.ExpandToInclude(dab_rect.x1 - 1, dab_rect.y1 - 1);
        }
        // Sem trecho conhecido dentro do ladrilho, vale o ladrilho inteiro.
        const RectI touched = dab_rect.IsEmpty()
            ? RectI(tile_left, tile_top, tile_left + Tile::SIZE, tile_top + Tile::SIZE)
            : dab_rect;
        last_dirty_rect.ExpandToInclude(touched.x0, touched.y0);
        last_dirty_rect.ExpandToInclude(touched.x1 - 1, touched.y1 - 1);
    }
}

} // namespace

BrushEngine::BrushEngine() noexcept {
    params_.mode = BrushPaintMode::Color;
    params_.size = 12.0;
    params_.density = 1.0;
    params_.hardness = 0.8;
    params_.spacing = 0.08;
}

void BrushEngine::SetParams(const BrushParams& params) noexcept {
    params_ = params;
    LOG_TRACE("Brush", "Parâmetros de pincel atualizados: tamanho={:.1f}, densidade={:.2f}", params_.size, params_.density);
}

void BrushEngine::BeginStroke(Canvas& canvas, const StrokePoint& initial_pt) {
    is_in_stroke_ = true;
    stroke_start_time_ = std::chrono::steady_clock::now();
    stroke_dab_count_ = 0;
    stroke_old_tiles_.clear();
    last_dirty_tiles_.clear();
    last_dirty_tile_rects_.clear();
    stabilizer_.Reset();
    interpolator_.Reset();
    last_dirty_rect_ = RectI();
    last_dab_pos_ = initial_pt.pos;
    has_last_dab_pos_ = false;
    smudge_accum_.Reset();
    smudge_mix_patch_.Reset();

    LOG_DEBUG("Brush", "Traço iniciado em ({:.1f}, {:.1f}), pressão={:.2f}, tam={:.1f}",
              initial_pt.pos.x, initial_pt.pos.y, initial_pt.pressure, params_.size);

    BeginStrokeColor(initial_pt);
    InkState ink{BaseColor(), picked_ink_color_, ink_r_, ink_g_, ink_b_};
    InitializeStrokeInk(canvas, ResolveTargetLayer(canvas), params_, initial_pt.pos, ink);
    picked_ink_color_ = ink.picked_ink_color;
    ink_r_ = ink.r;
    ink_g_ = ink.g;
    ink_b_ = ink.b;

    dab_rng_ = DabRng(StrokeSeed(initial_pt));
    BeginStrokeSensors(initial_pt);
    sketch_points_.clear();
    sketch_cells_.clear();
    sketch_cell_px_ = 0;
    ResetRibbon();
    has_airbrush_point_ = false;
    airbrush_debt_ = 0;
    last_event_ms_ = initial_pt.timestamp;
    stabilizer_.PushRawPoint(initial_pt);
    interpolator_.AddPoint(initial_pt, params_.spacing, params_.size, params_.min_size_ratio,
                           [this, &canvas](const StrokePoint& dab) {
                               StampDab(canvas, dab);
                           });
}

void BrushEngine::UpdateStroke(Canvas& canvas, const StrokePoint& raw_pt) {
    if (!is_in_stroke_) {
        return;
    }

    last_dirty_rect_ = RectI();
    last_dirty_tiles_.clear();
    last_dirty_tile_rects_.clear();
    stabilizer_.PushRawPoint(raw_pt);

    StrokePoint stepped;
    if (stabilizer_.StepTowardsTarget(stepped)) {
        interpolator_.AddPoint(stepped, params_.spacing, params_.size, params_.min_size_ratio,
                               [this, &canvas](const StrokePoint& dab) {
                                   StampDab(canvas, dab);
                               });
    }
    AirbrushTick(canvas, raw_pt.timestamp);
}

bool BrushEngine::StepCatchUp(Canvas& canvas) {
    if (!is_in_stroke_) {
        return false;
    }

    last_dirty_rect_ = RectI();
    last_dirty_tiles_.clear();
    last_dirty_tile_rects_.clear();
    StrokePoint stepped;
    if (stabilizer_.StepTowardsTarget(stepped)) {
        interpolator_.AddPoint(stepped, params_.spacing, params_.size, params_.min_size_ratio,
                               [this, &canvas](const StrokePoint& dab) {
                                   StampDab(canvas, dab);
                               });
        return true;
    }
    return false;
}

void BrushEngine::EndStroke(Canvas& canvas) {
    if (!is_in_stroke_) {
        return;
    }

    last_dirty_rect_ = RectI();
    last_dirty_tiles_.clear();
    last_dirty_tile_rects_.clear();

    while (stabilizer_.HasPendingDistance()) {
        const StrokePoint flushed = stabilizer_.FlushStep();
        interpolator_.AddPoint(flushed, params_.spacing, params_.size, params_.min_size_ratio,
                               [this, &canvas](const StrokePoint& dab) {
                                   StampDab(canvas, dab);
                               });
    }

    interpolator_.Finish([this, &canvas](const StrokePoint& dab) {
        StampDab(canvas, dab);
    });

    const auto elapsed_ms = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - stroke_start_time_).count();
    LOG_DEBUG("Brush", "Traço finalizado: {} dabs em {:.1f}ms (tiles modificados: {})",
              stroke_dab_count_, elapsed_ms, stroke_old_tiles_.size());

    Layer* active = ResolveTargetLayer(canvas);
    if (active && stroke_dab_count_ > 0) {
        active->Grid().PruneEmptyTiles();
        active->BumpRevision();
    }

    // O patch do dedo só vale dentro do traço; segurá-lo prenderia a memória até o próximo dedo.
    smudge_accum_.Release();
    smudge_mix_patch_.Release();

    is_in_stroke_ = false;
    ResetRibbon();   // libera a cobertura da fita (o traço já está no grid e no stroke_old_tiles_)
    has_last_dab_pos_ = false;
}

Layer* BrushEngine::ResolveTargetLayer(Canvas& canvas) const noexcept {
    return (target_layer_id_ == kActiveLayerTarget) ? canvas.ActiveLayer()
                                                    : canvas.FindLayerById(target_layer_id_);
}

void BrushEngine::StampSmudgeSubsteps(Canvas& canvas, const StrokePoint& dab, double step, double max_step) {
    const int count = static_cast<int>(std::ceil(step / max_step));
    const Vec2 start = last_dab_pos_;
    for (int i = 1; i <= count; ++i) {
        StrokePoint sub = dab;
        sub.pos = start + (dab.pos - start) * (static_cast<double>(i) / count);
        StampDab(canvas, sub);
    }
}

void BrushEngine::StampDab(Canvas& canvas, const StrokePoint& dab) {
    airbrush_point_ = dab;
    has_airbrush_point_ = true;
    if (params_.mode == BrushPaintMode::Smudge && has_last_dab_pos_) {
        const double step = (dab.pos - last_dab_pos_).Length();
        const double max_step = SmudgeMaxStepForDiameter(PressureDiameter(params_, dab.pressure));
        if (step > max_step * 1.001) {
            StampSmudgeSubsteps(canvas, dab, step, max_step);
            return;
        }
    }
    if (UsesRibbon(params_)) {
        RibbonStep(canvas, dab);
        return;
    }
    if (params_.sketch && params_.mode != BrushPaintMode::Smudge) {
        SketchStep(canvas, dab);
        return;
    }
    StepSensors(dab);
    if (!HasDabVariation(params_)) {
        StampOne(canvas, dab, Sensed(DabVariation{}));
        return;
    }
    StampVaried(canvas, dab);
}

// F17: N carimbos sorteados em volta do ponto do traço. Cada um vê o mesmo "ponto anterior", para a
// direção do traço (follow_direction) valer igual para todos; o quadro da ponta animada é trocado
// na cópia local dos parâmetros e devolvido ao fim.
void BrushEngine::StampVaried(Canvas& canvas, const StrokePoint& dab) {
    const double diameter = PressureDiameter(params_, dab.pressure);
    const Vec2 previous_pos = last_dab_pos_;
    const bool had_previous = has_last_dab_pos_;
    const BrushTipPtr first_frame = params_.custom_tip;
    const int count = DabCountOf(params_);
    for (int i = 0; i < count; ++i) {
        DabVariation variation = DrawDabVariation(dab_rng_, params_, diameter);
        if (params_.tip_frame_order == TipFrameOrder::Sequence && !params_.tip_frames.empty()) {
            variation.frame = stroke_dab_count_ % params_.tip_frames.size();   // corrente: A, B, A, B...
        }
        if (params_.tip_frames.size() > 1 && params_.tip_frames[variation.frame]) {
            params_.custom_tip = params_.tip_frames[variation.frame];
        }
        last_dab_pos_ = previous_pos;
        has_last_dab_pos_ = had_previous;
        StampOne(canvas, dab, Sensed(variation));
    }
    params_.custom_tip = first_frame;
}

void BrushEngine::StampOne(Canvas& canvas, const StrokePoint& dab, const DabVariation& variation) {
    stroke_dab_count_++;
    Layer* layer = ResolveTargetLayer(canvas);
    if (!layer || !layer->IsVisible() || layer->Type() == LayerType::Folder || layer->IsLocked() ||
        layer->IsLinework()) {
        return;
    }

    const double raw_diam = PressureDiameter(params_, dab.pressure) * variation.size_scale;
    const double eff_diam = std::max(1.0, raw_diam);
    const double radius = eff_diam * 0.5;
    // Calculado AQUI porque last_dab_pos_/has_last_dab_pos_ sao atualizados mais abaixo.
    const double smudge_fraction = has_last_dab_pos_
        ? SmudgeStepFraction((dab.pos - last_dab_pos_).Length(), eff_diam)
        : 1.0;
    const double subpixel_scale = std::clamp(raw_diam, 0.1, 1.0);

    const double dens_factor = PressureRatio(params_.min_density_ratio, dab.pressure);
    double dab_alpha =
        std::clamp(params_.density * dens_factor * subpixel_scale * variation.alpha_scale, 0.0, 1.0);

    double angle_rad = DegToRad(params_.tip_angle_deg);
    if (params_.follow_direction && has_last_dab_pos_) {
        const double move_dx = dab.pos.x - last_dab_pos_.x;
        const double move_dy = dab.pos.y - last_dab_pos_.y;
        if (move_dx * move_dx + move_dy * move_dy > 0.04) {
            angle_rad += std::atan2(move_dy, move_dx);
        }
    }
    angle_rad += variation.angle_rad;
    last_dab_pos_ = dab.pos;
    has_last_dab_pos_ = true;
    // O carimbo cai no ponto do traço + espalhamento; direção e dedo seguem o ponto do traço.
    const Vec2 pos = dab.pos + variation.offset;

    const double r_outer = radius + 0.5;
    const double r_outer2 = r_outer * r_outer;
    const double fade_range = 0.5 + radius * (1.0 - params_.hardness * variation.hardness_scale);
    const double r_inner = std::max(0.0, r_outer - fade_range);
    const double r_inner2 = r_inner * r_inner;

    const RectI bounds = ComputeClampedDabBounds(
        pos, r_outer, params_.custom_tip != nullptr, canvas.Width(), canvas.Height());
    if (bounds.x0 > bounds.x1 || bounds.y0 > bounds.y1) {
        return;
    }

    SparseGrid& grid = layer->Grid();

    // Smudge: o patch absorve o que esta sob a ponta ANTES de qualquer escrita deste dab.
    const bool is_smudge = (params_.mode == BrushPaintMode::Smudge);
    const bool use_mix_patch = is_smudge && AbsorbSmudgePatch(canvas, grid, pos, radius, smudge_fraction);

    const Color32 dab_color = DabColor(variation);
    InkState ink{dab_color, picked_ink_color_, ink_r_, ink_g_, ink_b_};
    UpdateDabInkDynamics(canvas, grid, params_, pos, ink, dab_alpha);
    picked_ink_color_ = ink.picked_ink_color;
    ink_r_ = ink.r;
    ink_g_ = ink.g;
    ink_b_ = ink.b;

    DabContext ctx;
    ctx.pos = pos;
    ctx.radius = radius;
    ctx.r_outer = r_outer;
    ctx.r_outer2 = r_outer2;
    ctx.r_inner2 = r_inner2;
    ctx.fade_range = fade_range;
    ctx.dab_alpha = dab_alpha;
    ctx.texture_dx = params_.texture_offset_x - (params_.texture_per_dab ? static_cast<int32_t>(std::floor(pos.x)) : 0);
    ctx.texture_dy = params_.texture_offset_y - (params_.texture_per_dab ? static_cast<int32_t>(std::floor(pos.y)) : 0);
    ctx.texture_strength =
        params_.texture_strength * PressureRatio(params_.texture_min_strength_ratio, dab.pressure) * variation.texture_scale;
    ctx.cos_ang = std::cos(-angle_rad);
    ctx.sin_ang = std::sin(-angle_rad);
    ctx.inv_radius = 1.0 / radius;
    ctx.inv_roundness = 1.0 / std::max(0.1, params_.roundness);
    ctx.active_color = dab_color;
    ctx.picked_ink_color = picked_ink_color_;
    ctx.ink_r = ink_r_;
    ctx.ink_g = ink_g_;
    ctx.ink_b = ink_b_;
    ApplyDabInk(ctx, variation, dab_color);
    ctx.dab_index = static_cast<uint32_t>(stroke_dab_count_);
    ctx.lock_alpha = layer->IsLockTransparency();
    ctx.selection = &canvas.GetSelection();
    ctx.params = &params_;
    ctx.grid = &grid;
    ctx.canvas_width = canvas.Width();
    ctx.canvas_height = canvas.Height();
    ctx.smudge_accum = (is_smudge && !use_mix_patch) ? &smudge_accum_ : nullptr;
    ctx.smudge_mix = use_mix_patch ? &smudge_mix_patch_ : nullptr;
    if (is_smudge) {
        ctx.dab_alpha = 1.0 - std::pow(1.0 - dab_alpha, smudge_fraction);
    }

    dab_work_list_.clear();
    CollectDabTileWorkItems(
        params_, grid, pos, r_outer2, r_inner2, bounds, stroke_old_tiles_, dab_work_list_);

    const std::vector<std::pair<int32_t, int32_t>> modified_tiles =
        BrushTileStamper::StampBatch(ctx, dab_work_list_);
    AccumulateDirtyTiles(modified_tiles, bounds, last_dirty_tiles_, last_dirty_tile_rects_, last_dirty_rect_);
}

void BrushEngine::NoteDirty(const std::vector<std::pair<int32_t, int32_t>>& tiles, const RectI& bounds) {
    AccumulateDirtyTiles(tiles, bounds, last_dirty_tiles_, last_dirty_tile_rects_, last_dirty_rect_);
}

} // namespace Draw
