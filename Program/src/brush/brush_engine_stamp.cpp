#include "brush_engine.hpp"
#include "dab_accelerator.hpp"

// BrushEngine: um carimbo depois de preparado (variações, contorno, tinta, umidade) e quem faz a
// conta por pixel dele: o BrushTileStamper de sempre ou, por opção, um acelerador (F64d).
// Separado de brush_engine.cpp (teto G5).

namespace Draw {

namespace {

// O que o acelerador sabe fazer hoje: o dedo com patch de mistura (pigmento, perceptual ou tinta
// própria), que é o carimbo mais caro do motor. O resto segue no caminho de sempre.
bool StrokeFitsAccelerator(const BrushParams& params, const Canvas& canvas, const Layer& layer,
                           bool paints_mask) noexcept {
    if (params.mode != BrushPaintMode::Smudge || paints_mask) {
        return false;
    }
    const bool mix_patch = params.mix_mode != ColorMixMode::Regular || params.smudge_paint > 0;
    const bool unsupported = params.smudge_tip_mix > 0 || UsesWetPaint(params) || UsesBristles(params) ||
                             UsesRibbon(params) || UsesBorder(params, params.mode) ||
                             params.tip_frames.size() > 1;
    return mix_patch && !unsupported && !layer.IsLockTransparency() && !canvas.GetSelection().HasSelection();
}

} // namespace

void BrushEngine::BeginStrokePatches(Canvas& canvas) {
    smudge_accum_.Reset();
    smudge_mix_patch_.Reset();
    accelerated_ = false;
    accelerated_patch_ready_ = false;
    Layer* layer = ResolveTargetLayer(canvas);
    if (accelerator_ && layer && StrokeFitsAccelerator(params_, canvas, *layer, paints_mask_)) {
        accelerated_ = accelerator_->BeginStroke(params_, canvas, TargetGrid(*layer));
    }
}

void BrushEngine::EndStrokePatches() {
    if (accelerated_) {
        accelerator_->EndStroke();
        accelerated_ = false;
    }
    // O patch do dedo só vale dentro do traço; segurá-lo prenderia a memória até o próximo dedo.
    smudge_accum_.Release();
    smudge_mix_patch_.Release();
}

void BrushEngine::FlushAcceleratedPixels() {
    if (accelerated_) {
        accelerator_->Flush();
    }
}

std::vector<std::pair<int32_t, int32_t>> BrushEngine::StampPaint(const DabContext& ctx,
                                                                 std::vector<TileWorkItem>& work) {
    if (!accelerated_) {
        return BrushTileStamper::StampBatch(ctx, work);
    }
    accelerator_->Stamp(ctx, work);
    // Sem conferir pixel a pixel o que mudou: todo ladrilho tocado conta como alterado.
    std::vector<std::pair<int32_t, int32_t>> touched;
    touched.reserve(work.size());
    for (const TileWorkItem& item : work) {
        touched.emplace_back(item.tx, item.ty);
    }
    return touched;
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

void BrushEngine::StampOne(Canvas& canvas, const StrokePoint& dab, const DabVariation& variation,
                           const DabInkOverride* ink_override) {
    DabContext ctx;
    RectI bounds{};
    dab_work_list_.clear();
    if (!PrepareDab(canvas, dab, variation, ink_override, ctx, bounds, dab_work_list_)) {
        return;
    }
    std::vector<std::pair<int32_t, int32_t>> modified_tiles;
    RectI border_bounds;
    // A borda é estampada ANTES da tinta e só uma vez por passo (as cerdas chamam StampOne com
    // override próprio; nesse caso o contorno fica desligado na primeira versão).
    if (!paints_mask_ && ink_override == nullptr) {
        StampBorder(canvas, ctx, dab_work_list_, modified_tiles, border_bounds);
    }
    const std::vector<std::pair<int32_t, int32_t>> paint_tiles = StampPaint(ctx, dab_work_list_);
    modified_tiles.insert(modified_tiles.end(), paint_tiles.begin(), paint_tiles.end());
    DepositWet(canvas, ctx, dab_work_list_);
    RectI dirty_bounds = bounds;
    if (!border_bounds.IsEmpty()) {
        dirty_bounds.ExpandToInclude(border_bounds.x0, border_bounds.y0);
        dirty_bounds.ExpandToInclude(border_bounds.x1 - 1, border_bounds.y1 - 1);
    }
    NoteDirty(modified_tiles, dirty_bounds);
}

} // namespace Draw
