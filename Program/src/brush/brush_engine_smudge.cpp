#include "brush_engine.hpp"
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

bool BrushEngine::AbsorbSmudgePatch(const Canvas& canvas, const SparseGrid& grid, Vec2 pos, double radius,
                                    double smudge_fraction) {
    // O dedo normal e sem tinta segue no acumulador original (golden byte a byte).
    const bool use_mix_patch = params_.mix_mode != ColorMixMode::Regular || params_.smudge_paint > 0.0 ||
                               params_.smudge_tip_mix > 0;
    if (!use_mix_patch) {
        smudge_accum_.Update(grid, pos, SmudgePatchExtent(params_), canvas.Width(), canvas.Height(),
                             params_.persistence);
        return false;
    }

    // Pincel com tinta própria começa o traço carregado; depois repõe por distância percorrida.
    const bool first = !smudge_mix_patch_.IsReady();
    double load_amount{};
    if (params_.smudge_paint > 0.0) {
        const double keep_paint = 1.0 - std::min(params_.smudge_paint, 1.0);
        load_amount = first ? 1.0 : 1.0 - std::pow(keep_paint, smudge_fraction);
    }
    smudge_mix_patch_.Update(grid, pos, SmudgePatchExtent(params_), canvas.Width(), canvas.Height(),
                             params_.persistence, params_.mix_mode, active_color_, load_amount);

    // Encostar a ponta não mistura nada: a mistura dentro da ponta vem com a distância percorrida.
    if (!first && params_.smudge_tip_mix > 0) {
        smudge_mix_patch_.MixAcrossTip(pos, radius, RateForStep(params_.smudge_tip_mix, smudge_fraction));
    }
    return true;
}

} // namespace Draw
