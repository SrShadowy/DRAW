#include "brush_engine.hpp"
#include "brush_wet_paint.hpp"
#include "brush_ink_dynamics.hpp"
#include "brush_tile_stamper.hpp"
#include "../core/base/logger.hpp"
#include "../tools/stroke_area.hpp"
#include <chrono>

namespace Draw {

namespace {

// Soma em `total_ms` o tempo que passou do ponto em que foi criado até sair de escopo.
class PaintClock {
public:
    explicit PaintClock(double& total_ms) noexcept : total_ms_(total_ms), start_(std::chrono::steady_clock::now()) {}
    ~PaintClock() { total_ms_ += Elapsed(); }
    PaintClock(const PaintClock&) = delete;
    PaintClock& operator=(const PaintClock&) = delete;
    [[nodiscard]] double Elapsed() const noexcept {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_).count();
    }

private:
    double& total_ms_;
    std::chrono::steady_clock::time_point start_;
};

} // namespace

void BrushEngine::BeginStroke(Canvas& canvas, const StrokePoint& initial_pt) {
    is_in_stroke_ = true;
    path_finished_ = false;
    closing_dabs_.clear();
    stroke_start_time_ = std::chrono::steady_clock::now();
    stroke_paint_ms_ = 0;
    const PaintClock paint_clock(stroke_paint_ms_);
    stroke_dab_count_ = 0;
    stroke_old_tiles_.clear();
    stroke_old_wet_tiles_.clear();
    stroke_border_coverage_.Clear();
    last_dirty_tiles_.clear();
    last_dirty_tile_rects_.clear();
    stabilizer_.Reset();
    interpolator_.Reset();
    last_dirty_rect_ = RectI();
    last_dab_pos_ = initial_pt.pos;
    has_last_dab_pos_ = false;
    Layer* target = ResolveTargetLayer(canvas);
    BeginStrokeArea(canvas, target, initial_pt.pos);   // antes do acelerador, que recebe a área pronta
    BeginStrokePatches(canvas);

    LOG_DEBUG("Brush", "Traço iniciado em ({:.1f}, {:.1f}), pressão={:.2f}, tam={:.1f}",
              initial_pt.pos.x, initial_pt.pos.y, initial_pt.pressure, params_.size);

    BeginStrokeColor(initial_pt);
    const bool wet_paint = target && UsesWetPaint(params_) && !paints_mask_;
    stroke_deposits_wet_ = wet_paint && !wet_from_host_;
    stroke_wet_clock_ = canvas.WetClock();
    stroke_wet_ = (wet_paint && params_.dry_pickup < kWetFull)
        ? WetPickup{&target->WetGrid(), stroke_wet_clock_, params_.dry_pickup}
        : WetPickup{};
    InkState ink{BaseColor(), picked_ink_color_, ink_r_, ink_g_, ink_b_};
    InitializeStrokeInk(canvas, target, params_, initial_pt.pos, ink, stroke_wet_);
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
    EndAcceleratedStep();
}

void BrushEngine::BeginStrokeArea(const Canvas& canvas, const Layer* target, Vec2 start) {
    stroke_has_area_ = target != nullptr && params_.stay_in_area &&
                       BuildStrokeArea(canvas, *target, start, params_.size / 2, params_.area_gap_px, stroke_area_);
}

void BrushEngine::UpdateStroke(Canvas& canvas, const StrokePoint& raw_pt) {
    if (!is_in_stroke_) {
        return;
    }
    const PaintClock paint_clock(stroke_paint_ms_);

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
    EndAcceleratedStep();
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
        EndAcceleratedStep();
        return true;
    }
    return false;
}

bool BrushEngine::StampClosingDab(Canvas& canvas) {
    const auto keep = [this](const StrokePoint& dab) { closing_dabs_.push_back(dab); };
    while (closing_dabs_.empty() && !path_finished_) {
        if (stabilizer_.HasPendingDistance()) {
            interpolator_.AddPoint(stabilizer_.FlushStep(), params_.spacing, params_.size,
                                   params_.min_size_ratio, keep);
        } else {
            interpolator_.Finish(keep);
            path_finished_ = true;
        }
    }
    if (closing_dabs_.empty()) {
        return false;
    }
    StampDab(canvas, closing_dabs_.front());
    closing_dabs_.pop_front();
    return true;
}

bool BrushEngine::StepStrokePath(Canvas& canvas) {
    last_dirty_rect_ = RectI();
    last_dirty_tiles_.clear();
    last_dirty_tile_rects_.clear();
    return is_in_stroke_ && StampClosingDab(canvas);
}

void BrushEngine::FinishStrokePath(Canvas& canvas) {
    last_dirty_rect_ = RectI();
    last_dirty_tiles_.clear();
    last_dirty_tile_rects_.clear();
    while (is_in_stroke_ && StampClosingDab(canvas)) {
    }
}

void BrushEngine::EndStroke(Canvas& canvas) {
    if (!is_in_stroke_) {
        return;
    }
    const PaintClock paint_clock(stroke_paint_ms_);
    FinishStrokePath(canvas);
    FlushAcceleratedPixels();   // antes de podar e de fechar o traço: os ladrilhos têm de estar em dia

    const auto elapsed_ms = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - stroke_start_time_).count();
    // "em" é o relógio do traço inteiro (inclui a mão e a tela); "pintando" é só o motor.
    const double release_ms = paint_clock.Elapsed();   // com a placa, a volta dos pixels aos ladrilhos
    LOG_DEBUG("Brush", "Traço finalizado: {} dabs em {:.1f}ms, {:.1f}ms pintando pel{}, {:.1f}ms deles ao soltar (tiles modificados: {})",
              stroke_dab_count_, elapsed_ms, stroke_paint_ms_ + release_ms,
              accelerated_ ? "a placa" : "o processador", release_ms, stroke_old_tiles_.size());

    Layer* active = ResolveTargetLayer(canvas);
    if (active && stroke_dab_count_ > 0) {
        TargetGrid(*active).PruneEmptyTiles();
        if (stroke_border_coverage_.ActiveTileCount() > 0) {
            stroke_border_coverage_.PruneEmptyTiles();
        }
        active->BumpRevision();
        // F21h: um traço = um passo de secagem. Aqui, e não na confirmação da tela, para o Host
        // (traços dele e dos convidados) e a réplica contarem igual; o commit do coop leva o valor.
        // Traço na máscara (F25) não é tinta: não anda o relógio.
        if (!wet_from_host_ && !paints_mask_) {
            canvas.AdvanceWetClock();
        }
    }

    EndStrokePatches();
    stroke_area_.Clear();
    stroke_has_area_ = false;

    is_in_stroke_ = false;
    stroke_wet_ = WetPickup{};
    stroke_deposits_wet_ = false;
    ResetRibbon();   // libera a cobertura da fita (o traço já está no grid e no stroke_old_tiles_)
    has_last_dab_pos_ = false;
}

} // namespace Draw

