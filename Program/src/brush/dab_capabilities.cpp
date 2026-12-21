#include "dab_capabilities.hpp"
#include "brush_dab_variation.hpp"
#include "../core/canvas/canvas.hpp"

namespace Draw {

namespace {

// O modo e, no dedo, qual dos dois patches ele usa (a mesma regra de BrushEngine::AbsorbInkPatch).
DabFeature ModeFeature(const BrushParams& params) noexcept {
    switch (params.mode) {
        case BrushPaintMode::Color: return DabFeature::ModeColor;
        case BrushPaintMode::Brush: return DabFeature::ModeBrush;
        case BrushPaintMode::WaterColor: return DabFeature::ModeWaterColor;
        case BrushPaintMode::Marker: return DabFeature::ModeMarker;
        case BrushPaintMode::BinaryPen: return DabFeature::ModeBinaryPen;
        case BrushPaintMode::Eraser: return DabFeature::ModeEraser;
        case BrushPaintMode::Blur: return DabFeature::ModeBlur;
        case BrushPaintMode::Smudge: break;
    }
    const bool mix_patch = params.mix_mode != ColorMixMode::Regular || params.smudge_paint > 0 ||
                           params.smudge_tip_mix > 0;
    return mix_patch ? DabFeature::SmudgeMixPatch : DabFeature::SmudgePlain;
}

// Nome de cada recurso, na ordem dos bits de DabFeature.
constexpr const char* kFeatureNames[kDabFeatureCount] = {
    "pincel no modo Cor",
    "pincel no modo Pincel",
    "pincel no modo Aquarela",
    "pincel no modo Marcador",
    "caneta binária",
    "borracha",
    "desfoque",
    "dedo sem mistura",
    "dedo com mistura",
    "mistura perceptual",
    "mistura de pigmento",
    "ponta customizada",
    "ponta animada",
    "textura",
    "variação por carimbo",
    "dedo com tinta própria",
    "mistura dentro da ponta",
    "pincel que carrega tinta",
    "tinta molhada",
    "cerdas",
    "fita",
    "contorno",
    "modo sketch",
    "seleção ativa",
    "transparência travada",
    "pintando a máscara",
    "simetria ligada",
    "dentro de uma sala",
};

} // namespace

DabFeatures StrokeRequirements(const BrushParams& params, const Canvas& canvas, const Layer& layer,
                               bool paints_mask, DabFeatures context) noexcept {
    const bool smudge = params.mode == BrushPaintMode::Smudge;
    DabFeatures needs = context | ModeFeature(params);
    const auto add = [&needs](bool used, DabFeature feature) {
        if (used) {
            needs = needs | feature;
        }
    };
    const bool mixes = smudge || UsesCarryInk(params);   // só quem tem patch usa o espaço de mistura
    add(mixes && params.mix_mode == ColorMixMode::Perceptual, DabFeature::MixPerceptual);
    add(mixes && params.mix_mode == ColorMixMode::Pigment, DabFeature::MixPigment);
    add(params.custom_tip != nullptr, DabFeature::CustomTip);
    add(params.tip_frames.size() > 1, DabFeature::TipFrames);
    add(params.texture != nullptr, DabFeature::Texture);
    add(HasDabVariation(params), DabFeature::DabVariation);
    add(smudge && params.smudge_paint > 0, DabFeature::PaintLoad);
    add(smudge && params.smudge_tip_mix > 0, DabFeature::TipMix);
    add(UsesCarryInk(params), DabFeature::CarryInk);
    add(UsesWetPaint(params), DabFeature::WetPaint);
    add(UsesBristles(params), DabFeature::Bristles);
    add(UsesRibbon(params), DabFeature::Ribbon);
    add(UsesBorder(params, params.mode), DabFeature::Border);
    add(params.sketch && !smudge, DabFeature::Sketch);
    add(canvas.GetSelection().HasSelection(), DabFeature::Selection);
    add(layer.IsLockTransparency() && !paints_mask, DabFeature::LockedAlpha);
    add(paints_mask, DabFeature::MaskTarget);
    return needs;
}

const char* FirstFeatureName(DabFeatures missing) noexcept {
    for (int bit = 0; bit < kDabFeatureCount; ++bit) {
        if ((missing >> bit) & 1u) {
            return kFeatureNames[bit];
        }
    }
    return "";
}

} // namespace Draw
