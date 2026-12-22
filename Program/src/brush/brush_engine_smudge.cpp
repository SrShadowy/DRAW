#include "brush_engine.hpp"
#include "dab_accelerator.hpp"
#include <algorithm>
#include <cmath>

// BrushEngine: o que o dedo (Smudge) faz antes de carimbar. Separado de brush_engine.cpp (teto G5).

namespace Draw {

namespace {

// Lado do patch do dedo: cobre o maior dab possivel do traco (tamanho maximo, ponta rotacionada).
int32_t SmudgePatchExtent(const BrushParams& params) noexcept {
    constexpr double kRotatedTipDiagonal = 1.41421356;
    const double r_outer = std::max(1.0, params.size) * 0.5 + 0.5;
    const double bound = (params.custom_tip != nullptr) ? r_outer * kRotatedTipDiagonal : r_outer;
    return static_cast<int32_t>(std::ceil(2.0 * bound)) + kSmudgePatchMarginPx;
}

constexpr double kUnit = 1;

// Taxa `rate` [0, 1] por comprimento de referência aplicada a um passo de `fraction` desse comprimento.
double RateForStep(double rate, double fraction) noexcept {
    return kUnit - std::pow(kUnit - std::min(rate, kUnit), fraction);
}

} // namespace

bool BrushEngine::AbsorbInkPatch(const Canvas& canvas, const SparseGrid& grid, Vec2 pos, double radius,
                                 double smudge_fraction, bool is_smudge, Color32 dab_color) {
    const bool carry_ink = UsesCarryInk(params_);
    // O dedo normal e sem tinta segue no acumulador original (golden byte a byte).
    const bool use_mix_patch = is_smudge
        ? (params_.mix_mode != ColorMixMode::Regular || params_.smudge_paint > 0.0 || params_.smudge_tip_mix > 0)
        : carry_ink;
    if (!use_mix_patch && accelerated_) {
        // O patch do dedo simples também mora no acelerador; o primeiro carimbo não guarda nada.
        MixPatchAbsorb absorb;
        absorb.center = pos;
        absorb.extent = SmudgePatchExtent(params_);
        absorb.keep = accelerated_patch_ready_ ? params_.persistence : double{};
        absorb.plain = true;
        accelerator_->AbsorbMixPatch(absorb);
        accelerated_patch_ready_ = true;
        return false;
    }
    if (!use_mix_patch) {
        smudge_accum_.Update(grid, pos, SmudgePatchExtent(params_), canvas.Width(), canvas.Height(),
                             params_.persistence);
        return false;
    }

    // Pincel que carrega tinta começa o traço carregado (a cor ativa); depois repõe por distância
    // percorrida. O dedo com tinta própria usa a mesma regra, com o controle dele.
    const bool first = accelerated_ ? !accelerated_patch_ready_ : !smudge_mix_patch_.IsReady();
    double load_amount{};
    if (is_smudge && params_.smudge_paint > 0.0) {
        const double keep_paint = 1.0 - std::min(params_.smudge_paint, 1.0);
        load_amount = first ? 1.0 : 1.0 - std::pow(keep_paint, smudge_fraction);
    }
    if (carry_ink) {
        const double keep_paint = kUnit - std::min(params_.ink_charge, kUnit);
        load_amount = first ? kUnit : kUnit - std::pow(keep_paint, smudge_fraction);
    }
    const Color32 load_color = is_smudge ? active_color_ : dab_color;
    if (accelerated_) {
        // O patch mora no acelerador; o traço só é aceito sem umidade.
        const double keep = first ? double{} : params_.persistence;   // o primeiro carimbo não guarda nada
        // Encostar a ponta não mistura nada (a mesma regra do caminho de sempre, logo abaixo).
        const bool mixes_tip = !first && params_.smudge_tip_mix > 0;
        const double tip_mix = mixes_tip ? RateForStep(params_.smudge_tip_mix, smudge_fraction) : double{};
        accelerator_->AbsorbMixPatch(MixPatchAbsorb{pos, SmudgePatchExtent(params_), keep, params_.mix_mode,
                                                    load_color, load_amount, radius, tip_mix});
        accelerated_patch_ready_ = true;
        return true;
    }
    smudge_mix_patch_.Update(grid, pos, SmudgePatchExtent(params_), canvas.Width(), canvas.Height(),
                             params_.persistence, params_.mix_mode, load_color, load_amount, stroke_wet_);

    // Encostar a ponta não mistura nada: a mistura dentro da ponta vem com a distância percorrida.
    if (!first && params_.smudge_tip_mix > 0) {
        smudge_mix_patch_.MixAcrossTip(pos, radius, RateForStep(params_.smudge_tip_mix, smudge_fraction));
    }
    return true;
}

// Um passo longo do dedo vira vários sub-dabs (sem faixas); cada um passa pelo caminho normal.
void BrushEngine::StampSmudgeSubsteps(Canvas& canvas, const StrokePoint& dab, double step,
                                      double max_step) {
    const int count = static_cast<int>(std::ceil(step / max_step));
    const Vec2 start = last_dab_pos_;
    for (int i = 1; i <= count; ++i) {
        StrokePoint sub = dab;
        sub.pos = start + (dab.pos - start) * (static_cast<double>(i) / count);
        StampDab(canvas, sub);
    }
}

} // namespace Draw
