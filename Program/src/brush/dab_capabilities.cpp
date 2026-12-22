#include "dab_capabilities.hpp"
#include "brush_dab_variation.hpp"
#include "../core/canvas/canvas.hpp"
#include <array>

namespace Draw {

namespace {

// O modo e, no dedo, qual dos dois patches ele usa (a mesma regra de BrushEngine::AbsorbInkPatch).
DabFeature ModeFeature(const BrushParams& params) noexcept {
    // Pincel que carrega tinta: quem deposita é o patch (BrushTileStamper::StampBatch dá prioridade
    // a ele), igual nos três modos que o aceitam. O modo não é um requisito à parte.
    if (UsesCarryInk(params)) {
        return DabFeature::CarryInk;
    }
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
static_assert(static_cast<uint64_t>(DabFeature::RoomSession) == (uint64_t{1} << (kDabFeatureCount - 1)),
              "Atualize kDabFeatureCount e kFeatureNames ao acrescentar um DabFeature");
constexpr std::array<const char*, kDabFeatureCount> kFeatureNames = {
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

constexpr bool AllFeatureNamesPresent() noexcept {
    for (const char* name : kFeatureNames) {
        if (name == nullptr) {
            return false;
        }
    }
    return true;
}
static_assert(AllFeatureNamesPresent(), "Todo DabFeature precisa de nome em kFeatureNames");

// Decomposição exaustiva de BrushParams: a quantidade de nomes tem de bater com os campos do
// agregado. Um campo novo em brush_params.hpp quebra a compilação aqui, no arquivo que decide os
// DabFeatures do traço: decida se ele vira requisito (e acrescente a prova em DabCapabilities ou
// GpuDab) antes de só pôr o nome na lista.
void CheckBrushParamsInventory(const BrushParams& params) noexcept {
    [[maybe_unused]] const auto& [name, mode, size, min_size_ratio, density, min_density_ratio, hardness,
                                  color_blending, dilution, persistence, spacing, mix_mode, smudge_paint,
                                  smudge_tip_mix, custom_tip, tip_angle_deg, follow_direction, roundness,
                                  texture_name, texture_strength, blotmap_name, scatter, dab_count, size_jitter,
                                  opacity_jitter, rotation_jitter_deg, tip_frames, tip_frame_order, ribbon,
                                  ribbon_scale, sketch, sketch_line_width, sketch_offset, sketch_density,
                                  sketch_magnetify, sketch_link_previous, texture, texture_mode,
                                  texture_min_strength_ratio, texture_offset_x, texture_offset_y, texture_per_dab,
                                  color_hue_jitter_deg, color_saturation_jitter, color_value_jitter,
                                  color_jitter_per_stroke, sensors, airbrush, airbrush_rate, stabilizer, carry_ink,
                                  ink_charge, bristle_count, bristle_spread, bristle_width, bristle_tilt,
                                  wet_paint, wet_strokes, dry_pickup, border] = params;
}

} // namespace

DabFeatures StrokeRequirements(const BrushParams& params, const Canvas& canvas, const Layer& layer,
                               bool paints_mask, DabFeatures context) noexcept {
    CheckBrushParamsInventory(params);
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
