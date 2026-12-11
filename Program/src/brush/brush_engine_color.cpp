// Editor de pincel, bloco 4 — variação de cor no motor. Por traço: a cor é sorteada uma vez no
// começo, por um gerador próprio (a sequência dos carimbos não muda). Por carimbo: o deslocamento vem
// do sorteio do carimbo (DrawDabVariation). Sem variação, a cor é a ativa, lida na hora (o de antes).
#include "brush_engine.hpp"
#include "brush_dab_variation.hpp"
#include "color_jitter.hpp"

namespace Draw {

namespace {

// Sal da semente da cor por traço (gerador separado do sorteio dos carimbos).
constexpr uint64_t kStrokeColorSeedSalt = 0xC0105EEDC0105EEDull;

} // namespace

Color32 BrushEngine::BaseColor() const noexcept {
    return (HasColorJitter(params_) && params_.color_jitter_per_stroke) ? stroke_color_ : active_color_;
}

void BrushEngine::BeginStrokeColor(const StrokePoint& initial_pt) {
    stroke_color_ = active_color_;
    if (HasColorJitter(params_) && params_.color_jitter_per_stroke) {
        DabRng color_rng(StrokeSeed(initial_pt) ^ kStrokeColorSeedSalt);
        DabVariation once;
        DrawColorJitter(color_rng, params_, once);
        stroke_color_ = JitterColor(active_color_, once.hue_deg, once.saturation, once.value);
    }
}

Color32 BrushEngine::DabColor(const DabVariation& variation, const Color32* base_override) const noexcept {
    const Color32 base = base_override ? *base_override : BaseColor();
    return variation.has_color ? JitterColor(base, variation.hue_deg, variation.saturation, variation.value)
                               : base;
}

// Modos secos: a tinta do carimbo é a cor sorteada. Nos molhados (Pincel, Aquarela) ela já entrou
// como tinta fresca nas dinâmicas e se mistura com a da ponta. `force_color` é a cerda da F21g: a
// cor já foi carregada por ela, então vence a dinâmica de uma cor só.
void BrushEngine::ApplyDabInk(DabContext& ctx, const DabVariation& variation, Color32 dab_color,
                              bool force_color) const noexcept {
    const bool wet = params_.mode == BrushPaintMode::Brush || params_.mode == BrushPaintMode::WaterColor;
    if (!force_color && (wet || !variation.has_color)) {
        return;
    }
    ctx.ink_r = dab_color.r;
    ctx.ink_g = dab_color.g;
    ctx.ink_b = dab_color.b;
}

} // namespace Draw
