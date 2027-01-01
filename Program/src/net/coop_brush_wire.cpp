#include "coop_brush_wire.hpp"
#include "coop_edit_messages.hpp"
#include <bit>

namespace Draw::Coop {

namespace {

// F18: bits do modo Sketch num único byte.
constexpr uint8_t kSketchOn = 1;
constexpr uint8_t kSketchMagnetify = 2;
constexpr uint8_t kSketchLinkPrevious = 4;
constexpr uint8_t kSketchAllFlags = kSketchOn | kSketchMagnetify | kSketchLinkPrevious;
constexpr uint8_t kMaxTextureMode = static_cast<uint8_t>(BrushTextureMode::Subtract);

constexpr uint8_t kMaxMixMode = static_cast<uint8_t>(ColorMixMode::Pigment);
constexpr uint8_t kMaxPaintMode = static_cast<uint8_t>(BrushPaintMode::Smudge);
constexpr int32_t kMaxStabilizer = static_cast<int32_t>(StabilizerLevel::S7);
constexpr double kMaxSpacing = 10.0;

// F17/F18/F19: lida depois do bloco antigo, na mesma ordem do WriteParams.
bool ReadVariation(Reader& r, BrushParams& p) {
    p.scatter = r.F64();
    p.size_jitter = r.F64();
    p.opacity_jitter = r.F64();
    p.rotation_jitter_deg = r.F64();
    p.dab_count = r.I32();
    p.tip_frames.clear();
    p.sketch_line_width = r.F64();
    p.sketch_offset = r.F64();
    p.sketch_density = r.F64();
    const uint8_t sketch_flags = r.U8();
    p.sketch = (sketch_flags & kSketchOn) != 0;
    p.sketch_magnetify = (sketch_flags & kSketchMagnetify) != 0;
    p.sketch_link_previous = (sketch_flags & kSketchLinkPrevious) != 0;
    const uint8_t texture_mode = r.U8();
    p.texture_min_strength_ratio = r.F64();
    const uint8_t airbrush = r.U8();
    p.airbrush_rate = r.F64();
    const uint8_t mix_mode = r.U8();
    p.smudge_paint = r.F64();
    p.smudge_tip_mix = r.F64();
    const uint8_t frame_order = r.U8();
    const uint8_t ribbon = r.U8();
    p.ribbon_scale = r.F64();
    p.ribbon = (ribbon != 0);
    p.texture_offset_x = r.I32();
    p.texture_offset_y = r.I32();
    const uint8_t per_dab = r.U8();
    p.texture_per_dab = (per_dab != 0);
    p.color_hue_jitter_deg = r.F64();
    p.color_saturation_jitter = r.F64();
    p.color_value_jitter = r.F64();
    const uint8_t per_stroke = r.U8();
    p.color_jitter_per_stroke = (per_stroke != 0);
    // F21f: pincel que carrega tinta (patch de várias cores).
    const uint8_t carry_ink = r.U8();
    p.ink_charge = r.F64();
    p.carry_ink = (carry_ink != 0);
    // F21g: cerdas (contagem, abertura, espessura e inclinação).
    const int32_t bristle_count = r.I32();
    p.bristle_spread = r.F64();
    p.bristle_width = r.F64();
    p.bristle_tilt = r.F64();
    p.bristle_count = static_cast<int>(bristle_count);
    // F21h: tinta molhada entre traços (protocolo 6).
    const uint8_t wet_paint = r.U8();
    const int32_t wet_strokes = r.I32();
    p.dry_pickup = r.F64();
    p.wet_paint = (wet_paint != 0);
    p.wet_strokes = static_cast<int>(wet_strokes);
    // Contorno do traço (protocolo 7): a cor é um valor próprio, enviado junto com o pincel.
    const uint8_t border_enabled = r.U8();
    const uint32_t border_color = r.U32();
    const double border_width = r.F64();
    const double border_hardness = r.F64();
    const double border_opacity = r.F64();
    const uint8_t stay_in_area = r.U8();   // F65 (protocolo 16)
    p.stay_in_area = (stay_in_area != 0);
    p.area_gap_px = r.U8();
    p.border.SetEnabled(border_enabled == 1);
    p.border.SetColor(std::bit_cast<Color32>(border_color));
    p.border.SetWidthPx(border_width);
    p.border.SetHardness(border_hardness);
    p.border.SetOpacity(border_opacity);
    p.mix_mode = static_cast<ColorMixMode>(mix_mode);
    p.tip_frame_order = static_cast<TipFrameOrder>(frame_order);
    p.texture_mode = static_cast<BrushTextureMode>(texture_mode);
    p.airbrush = airbrush != 0;
    p.texture = nullptr;   // a máscara vem por hash (CustomTipData), como a ponta
    const bool offsets_ok = p.texture_offset_x >= 0 && p.texture_offset_x < kMaxTextureDimension &&
                            p.texture_offset_y >= 0 && p.texture_offset_y < kMaxTextureDimension && per_dab <= 1;
    const bool color_ok = FiniteWithin(p.color_hue_jitter_deg, kMaxHueJitterDeg) && p.color_hue_jitter_deg >= 0 &&
                          InUnit(p.color_saturation_jitter) && InUnit(p.color_value_jitter) && per_stroke <= 1;
    const bool carry_ok = carry_ink <= 1 && InUnit(p.ink_charge);
    const bool bristle_ok = bristle_count >= 0 && bristle_count <= kMaxBristles &&
                            InUnit(p.bristle_spread) &&
                            p.bristle_width >= kMinBristleWidth &&
                            p.bristle_width <= kMaxBristleWidth && InUnit(p.bristle_tilt);
    const bool wet_ok = wet_paint <= 1 && wet_strokes >= kMinWetStrokes && wet_strokes <= kMaxWetStrokes &&
                        InUnit(p.dry_pickup);
    const bool border_ok = border_enabled <= 1 &&
                           p.border.WidthPx() >= kMinBorderWidthPx && p.border.WidthPx() <= kMaxBorderWidthPx &&
                           InUnit(p.border.Hardness()) && InUnit(p.border.Opacity());
    return r.Ok() && offsets_ok && color_ok && carry_ok && bristle_ok && wet_ok && border_ok && stay_in_area <= 1 &&
           p.area_gap_px <= kMaxAreaGapPx &&
           mix_mode <= kMaxMixMode &&
           InUnit(p.smudge_paint) && InUnit(p.smudge_tip_mix) &&
           frame_order <= static_cast<uint8_t>(TipFrameOrder::Sequence) && ribbon <= 1 &&
           std::isfinite(p.ribbon_scale) && p.ribbon_scale >= kMinRibbonScale && p.ribbon_scale <= kMaxRibbonScale &&
           texture_mode <= kMaxTextureMode && InUnit(p.texture_min_strength_ratio) && airbrush <= 1 &&
           FiniteWithin(p.airbrush_rate, kMaxAirbrushRate) && p.airbrush_rate >= 0 &&
           sketch_flags <= kSketchAllFlags && p.sketch_line_width >= 1 &&
           FiniteWithin(p.sketch_line_width, kMaxSketchLineWidthPx) && InUnit(p.sketch_offset) &&
           InUnit(p.sketch_density) && FiniteWithin(p.scatter, kMaxScatterDiameters) && p.scatter >= 0 &&
           InUnit(p.size_jitter) && InUnit(p.opacity_jitter) &&
           FiniteWithin(p.rotation_jitter_deg, kMaxRotationJitterDeg) && p.rotation_jitter_deg >= 0 &&
           p.dab_count >= 1 && p.dab_count <= kMaxDabCount;
}

// Bloco 5: sensores, no fim (contagem, e por ligação: alvo, entrada, pontos da curva).
void WriteSensors(Writer& w, const std::vector<SensorLink>& links) {
    w.U8(static_cast<uint8_t>(links.size()));
    for (const SensorLink& link : links) {
        w.U8(static_cast<uint8_t>(link.target));
        w.U8(static_cast<uint8_t>(link.input));
        w.U8(static_cast<uint8_t>(link.curve.size()));
        for (const CurvePoint& point : link.curve) {
            w.F64(point.x);
            w.F64(point.y);
        }
    }
}

bool ReadSensors(Reader& r, std::vector<SensorLink>& links) {
    links.clear();
    const uint8_t count = r.U8();
    if (!r.Ok() || count > kMaxSensorLinks) {
        return false;
    }
    for (uint8_t i = 0; i < count; ++i) {
        SensorLink link;
        const uint8_t target = r.U8();
        const uint8_t input = r.U8();
        const uint8_t points = r.U8();
        if (!r.Ok() || points > kMaxCurvePoints) {
            return false;
        }
        link.target = static_cast<SensorTarget>(target);
        link.input = static_cast<SensorInput>(input);
        link.curve.clear();
        for (uint8_t k = 0; k < points; ++k) {
            const double x = r.F64();
            const double y = r.F64();
            link.curve.push_back({x, y});
        }
        links.push_back(std::move(link));
    }
    return r.Ok() && IsValidSensorList(links);
}

} // namespace

void WriteParams(Writer& w, const BrushParams& p) {
    w.U8(static_cast<uint8_t>(p.mode));
    for (double v : {p.size, p.min_size_ratio, p.density, p.min_density_ratio, p.hardness,
                     p.color_blending, p.dilution, p.persistence, p.spacing, p.tip_angle_deg,
                     p.roundness, p.texture_strength}) {
        w.F64(v);
    }
    w.U8(p.follow_direction ? 1 : 0);
    w.Str(p.texture_name);
    w.Str(p.blotmap_name);
    w.I32(static_cast<int32_t>(p.stabilizer));
    for (double v : {p.scatter, p.size_jitter, p.opacity_jitter, p.rotation_jitter_deg}) {
        w.F64(v);
    }
    w.I32(p.dab_count);
    for (double v : {p.sketch_line_width, p.sketch_offset, p.sketch_density}) {
        w.F64(v);
    }
    w.U8(static_cast<uint8_t>((p.sketch ? kSketchOn : 0) | (p.sketch_magnetify ? kSketchMagnetify : 0) |
                              (p.sketch_link_previous ? kSketchLinkPrevious : 0)));
    w.U8(static_cast<uint8_t>(p.texture_mode));
    w.F64(p.texture_min_strength_ratio);
    w.U8(p.airbrush ? 1 : 0);
    w.F64(p.airbrush_rate);
    w.U8(static_cast<uint8_t>(p.mix_mode));
    w.F64(p.smudge_paint);
    w.F64(p.smudge_tip_mix);
    w.U8(static_cast<uint8_t>(p.tip_frame_order));
    w.U8(p.ribbon ? 1 : 0);
    w.F64(p.ribbon_scale);
    w.I32(p.texture_offset_x);
    w.I32(p.texture_offset_y);
    w.U8(p.texture_per_dab ? 1 : 0);
    w.F64(p.color_hue_jitter_deg);
    w.F64(p.color_saturation_jitter);
    w.F64(p.color_value_jitter);
    w.U8(p.color_jitter_per_stroke ? 1 : 0);
    // F21f: pincel que carrega tinta (patch de várias cores).
    w.U8(p.carry_ink ? 1 : 0);
    w.F64(p.ink_charge);
    // F21g: cerdas (contagem, abertura, espessura e inclinação).
    w.I32(p.bristle_count);
    w.F64(p.bristle_spread);
    w.F64(p.bristle_width);
    w.F64(p.bristle_tilt);
    // F21h: tinta molhada entre traços (protocolo 6).
    w.U8(p.wet_paint ? 1 : 0);
    w.I32(p.wet_strokes);
    w.F64(p.dry_pickup);
    // Contorno do traço (protocolo 7).
    w.U8(p.border.Enabled() ? 1 : 0);
    w.U32(std::bit_cast<uint32_t>(p.border.Color()));
    w.F64(p.border.WidthPx());
    w.F64(p.border.Hardness());
    w.F64(p.border.Opacity());
    w.U8(p.stay_in_area ? 1 : 0);   // F65 (protocolo 16)
    w.U8(static_cast<uint8_t>(p.area_gap_px));
    WriteSensors(w, p.sensors);
}

// Leitura SEQUENCIADA (uma chamada por instrucao): a ordem de avaliacao de argumentos nao e
// definida em C++ (ficha 16 §8).
bool ReadParams(Reader& r, BrushParams& p) {
    const uint8_t mode = r.U8();
    p.size = r.F64();
    p.min_size_ratio = r.F64();
    p.density = r.F64();
    p.min_density_ratio = r.F64();
    p.hardness = r.F64();
    p.color_blending = r.F64();
    p.dilution = r.F64();
    p.persistence = r.F64();
    p.spacing = r.F64();
    p.tip_angle_deg = r.F64();
    p.roundness = r.F64();
    p.texture_strength = r.F64();
    const uint8_t follow = r.U8();
    p.texture_name = r.Str(kMaxResourceNameBytes);
    p.blotmap_name = r.Str(kMaxResourceNameBytes);
    const int32_t stabilizer = r.I32();
    const bool variation_ok = ReadVariation(r, p) && ReadSensors(r, p.sensors);
    p.mode = static_cast<BrushPaintMode>(mode);
    p.follow_direction = (follow != 0);
    p.stabilizer = static_cast<StabilizerLevel>(stabilizer);
    p.custom_tip = nullptr;
    return r.Ok() && variation_ok && mode <= kMaxPaintMode && follow <= 1 &&
           stabilizer >= 0 && stabilizer <= kMaxStabilizer &&
           std::isfinite(p.size) && p.size > 0.0 && p.size <= kMaxBrushSizePx &&
           InUnit(p.min_size_ratio) && InUnit(p.density) && InUnit(p.min_density_ratio) &&
           InUnit(p.hardness) && InUnit(p.color_blending) && InUnit(p.dilution) &&
           InUnit(p.persistence) && InUnit(p.roundness) && InUnit(p.texture_strength) &&
           std::isfinite(p.spacing) && p.spacing > 0.0 && p.spacing <= kMaxSpacing &&
           FiniteWithin(p.tip_angle_deg, kMaxAbsAngle);
}

void WriteStrokeCopies(Writer& w, const StrokeCopies& copies) {
    w.F64(copies.center.x);
    w.F64(copies.center.y);
    w.U8(static_cast<uint8_t>(copies.copies.size()));
    for (const StrokeCopy& copy : copies.copies) {
        w.F64(copy.m00);
        w.F64(copy.m01);
        w.F64(copy.m10);
        w.F64(copy.m11);
        w.U8(copy.reflects ? 1 : 0);
        w.F64(copy.angle_rad);
        w.F64(copy.offset.x);
        w.F64(copy.offset.y);
    }
}

bool ReadStrokeCopies(Reader& r, StrokeCopies& copies, double max_center) {
    copies.center.x = r.F64();
    copies.center.y = r.F64();
    const uint8_t count = r.U8();
    bool valid = r.Ok() && count <= kMaxStrokeCopies && FiniteWithin(copies.center.x, max_center) &&
                 FiniteWithin(copies.center.y, max_center);
    for (uint8_t i = 0; valid && i < count; ++i) {
        StrokeCopy copy;
        copy.m00 = r.F64();
        copy.m01 = r.F64();
        copy.m10 = r.F64();
        copy.m11 = r.F64();
        const uint8_t reflects = r.U8();
        copy.angle_rad = r.F64();
        copy.offset.x = r.F64();
        copy.offset.y = r.F64();
        copy.reflects = (reflects != 0);
        valid = r.Ok() && reflects <= 1 && FiniteWithin(copy.angle_rad, kMaxAbsAngle) &&
                FiniteWithin(copy.offset.x, max_center * kMaxStrokeCopyOffsetFactor) &&
                FiniteWithin(copy.offset.y, max_center * kMaxStrokeCopyOffsetFactor) &&
                FiniteWithin(copy.m00, kMaxStrokeCopyCoefficient) &&
                FiniteWithin(copy.m01, kMaxStrokeCopyCoefficient) &&
                FiniteWithin(copy.m10, kMaxStrokeCopyCoefficient) &&
                FiniteWithin(copy.m11, kMaxStrokeCopyCoefficient);
        copies.copies.push_back(copy);
    }
    return valid;
}

} // namespace Draw::Coop
