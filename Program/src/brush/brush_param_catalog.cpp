#include "brush_param_catalog.hpp"
#include "../core/base/ui_text_mark.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace Draw {

namespace {

// Acesso ao campo pelo ponteiro de membro: uma função por campo, sem repetir o nome dele.
template <double BrushParams::*Field>
double GetReal(const BrushParams& p) noexcept {
    return p.*Field;
}
template <double BrushParams::*Field>
void SetReal(BrushParams& p, double v) noexcept {
    p.*Field = v;
}
template <int BrushParams::*Field>
double GetInt(const BrushParams& p) noexcept {
    return p.*Field;
}
template <int BrushParams::*Field>
void SetInt(BrushParams& p, double v) noexcept {
    p.*Field = static_cast<int>(v);
}
template <bool BrushParams::*Field>
double GetToggle(const BrushParams& p) noexcept {
    return p.*Field ? 1 : 0;
}
template <bool BrushParams::*Field>
void SetToggle(BrushParams& p, double v) noexcept {
    p.*Field = (v != 0);
}
template <typename Enum, Enum BrushParams::*Field>
double GetChoice(const BrushParams& p) noexcept {
    return static_cast<double>(static_cast<int>(p.*Field));
}
template <typename Enum, Enum BrushParams::*Field>
void SetChoice(BrushParams& p, double v) noexcept {
    p.*Field = static_cast<Enum>(static_cast<int>(v));
}

// A borda mora num objeto (core/border_effect.hpp), então cada parâmetro tem o seu acessor.
double GetBorderEnabled(const BrushParams& p) noexcept {
    return p.border.Enabled() ? 1 : 0;
}
void SetBorderEnabled(BrushParams& p, double v) noexcept {
    p.border.SetEnabled(v != 0);
}
double GetBorderColor(const BrushParams& p) noexcept {
    return static_cast<double>(std::bit_cast<uint32_t>(p.border.Color()));
}
void SetBorderColor(BrushParams& p, double v) noexcept {
    const uint32_t packed = (std::isfinite(v) && v >= 0 && v <= 0xFFFFFFFFu)
                                ? static_cast<uint32_t>(std::llround(v))
                                : std::bit_cast<uint32_t>(Color32::Black());
    p.border.SetColor(std::bit_cast<Color32>(packed));
}
double GetBorderWidth(const BrushParams& p) noexcept {
    return p.border.WidthPx();
}
void SetBorderWidth(BrushParams& p, double v) noexcept {
    p.border.SetWidthPx(v);
}
double GetBorderHardness(const BrushParams& p) noexcept {
    return p.border.Hardness();
}
void SetBorderHardness(BrushParams& p, double v) noexcept {
    p.border.SetHardness(v);
}
double GetBorderOpacity(const BrushParams& p) noexcept {
    return p.border.Opacity();
}
void SetBorderOpacity(BrushParams& p, double v) noexcept {
    p.border.SetOpacity(v);
}

constexpr BrushParamStores kStoreAll = kStorePresetJson | kStoreCoop | kStoreToolState;
constexpr BrushParamStores kStoreShared = kStorePresetJson | kStoreCoop;   // fora do registro compacto

// Modos onde cada efeito existe (conferido no motor em 2026-12-09). Na dúvida, todos: mostrar um
// controle sem efeito não estraga nada; esconder um que vale, sim.
constexpr BrushModeMask kWetModes = BrushModeBit(BrushPaintMode::Brush) | BrushModeBit(BrushPaintMode::WaterColor);
// F21f: pincel que carrega tinta (patch de várias cores) — ver UsesCarryInk em brush_params.hpp.
constexpr BrushModeMask kInkCarryModes = BrushModeBit(BrushPaintMode::Color) |
                                        BrushModeBit(BrushPaintMode::Brush) |
                                        BrushModeBit(BrushPaintMode::WaterColor);
// F21g: cerdas substituem o carimbo único por sub-carimbos; dedo e desfoque ficam de fora.
constexpr BrushModeMask kBristleModes = BrushModeBit(BrushPaintMode::Color) |
                                        BrushModeBit(BrushPaintMode::Brush) |
                                        BrushModeBit(BrushPaintMode::WaterColor) |
                                        BrushModeBit(BrushPaintMode::Marker) |
                                        BrushModeBit(BrushPaintMode::Eraser) |
                                        BrushModeBit(BrushPaintMode::BinaryPen);
constexpr BrushModeMask kPersistenceModes = kWetModes | BrushModeBit(BrushPaintMode::Smudge);
constexpr BrushModeMask kMixModes = BrushModeBit(BrushPaintMode::Color) | kWetModes |
                                    BrushModeBit(BrushPaintMode::Marker) | BrushModeBit(BrushPaintMode::Smudge);
constexpr BrushModeMask kSmudgeOnly = BrushModeBit(BrushPaintMode::Smudge);
// Variação de cor: modos que pintam com a cor ativa (borracha, desfoque e dedo não).
constexpr BrushModeMask kColorJitterModes = static_cast<BrushModeMask>(
    kAllBrushModes & ~(BrushModeBit(BrushPaintMode::Eraser) | BrushModeBit(BrushPaintMode::Blur) |
                       BrushModeBit(BrushPaintMode::Smudge)));
// Fita: modos que pintam ou apagam com a cor ativa (ver UsesRibbon).
constexpr BrushModeMask kRibbonModes = static_cast<BrushModeMask>(
    kAllBrushModes & ~(BrushModeBit(BrushPaintMode::Smudge) | BrushModeBit(BrushPaintMode::Blur)));
// Contorno envolve só tinta: borracha, desfoque e dedo ficam de fora.
constexpr BrushModeMask kBorderModes = BrushModeBit(BrushPaintMode::Color) |
                                       BrushModeBit(BrushPaintMode::Brush) |
                                       BrushModeBit(BrushPaintMode::WaterColor) |
                                       BrushModeBit(BrushPaintMode::Marker) |
                                       BrushModeBit(BrushPaintMode::BinaryPen);
constexpr double kMaxPackedColor = static_cast<double>(0xFFFFFFFFu);

constexpr double kUnitMin = 0;
constexpr double kUnitMax = 1;
constexpr double kMaxPaintMode = static_cast<int>(BrushPaintMode::Smudge);
constexpr double kMaxMixMode = static_cast<int>(ColorMixMode::Pigment);
constexpr double kMaxTextureMode = static_cast<int>(BrushTextureMode::Subtract);
constexpr double kMaxStabilizer = static_cast<int>(StabilizerLevel::S7);
constexpr double kMaxTipFrameOrder = static_cast<int>(TipFrameOrder::Sequence);
constexpr double kMaxTextureOffset = kMaxTextureDimension - 1;   // a textura repete: mais que isso dá a volta

// Nomes das escolhas (os mesmos que o painel e o diálogo antigo mostravam).
constexpr std::array<std::string_view, 8> kModeNames = {
    DRAW_UI_TEXT("Draw::UiText", "Cor Normal / Caneta"), DRAW_UI_TEXT("Draw::UiText", "Pincel Misturador"), DRAW_UI_TEXT("Draw::UiText", "Aquarela Úmida"), DRAW_UI_TEXT("Draw::UiText", "Marcador Translúcido"),
    DRAW_UI_TEXT("Draw::UiText", "Linha Binária"), DRAW_UI_TEXT("Draw::UiText", "Borracha"), DRAW_UI_TEXT("Draw::UiText", "Desfoque"), DRAW_UI_TEXT("Draw::UiText", "Borrão / Smudge")};
constexpr std::array<std::string_view, 3> kMixNames = {DRAW_UI_TEXT("Draw::UiText", "Normal"), DRAW_UI_TEXT("Draw::UiText", "Perceptual"), DRAW_UI_TEXT("Draw::UiText", "Pigmento (tinta)")};
constexpr std::array<std::string_view, 2> kTextureModeNames = {DRAW_UI_TEXT("Draw::UiText", "Multiplicar"), DRAW_UI_TEXT("Draw::UiText", "Subtrair")};
constexpr std::array<std::string_view, 2> kFrameOrderNames = {DRAW_UI_TEXT("Draw::UiText", "Aleatória"), DRAW_UI_TEXT("Draw::UiText", "Em sequência")};
static_assert(kModeNames.size() == static_cast<size_t>(BrushPaintMode::Smudge) + 1);
static_assert(kMixNames.size() == static_cast<size_t>(ColorMixMode::Pigment) + 1);
static_assert(kTextureModeNames.size() == static_cast<size_t>(BrushTextureMode::Subtract) + 1);

std::span<const std::string_view> ChoicesFor(BrushParamId pid) noexcept {
    switch (pid) {
        case BrushParamId::Mode: return kModeNames;
        case BrushParamId::MixMode: return kMixNames;
        case BrushParamId::TextureMode: return kTextureModeNames;
        case BrushParamId::TipFrameOrder: return kFrameOrderNames;
        default: return {};
    }
}

struct Entry {
    BrushParamId pid;
    std::string_view id;
    std::string_view label;
    BrushParamGroup group;
    BrushParamKind kind;
    double min;
    double max;
    BrushModeMask modes;
    BrushParamStores stores;
    double (*get)(const BrushParams&) noexcept;
    void (*set)(BrushParams&, double) noexcept;
};

using G = BrushParamGroup;
using K = BrushParamKind;
using P = BrushParamId;
using BP = BrushParams;

// Fonte única. As chaves `id` são as do JSON antigo (algumas diferem do nome do campo: "min_size",
// "blend", "tip_angle", "rotation_jitter", "texture_min_strength").
constexpr std::array<Entry, kBrushParamCount> kEntries = {{
    {P::Mode, "mode", DRAW_UI_TEXT("Draw::UiText", "Modo"), G::Basic, K::Choice, 0, kMaxPaintMode, kAllBrushModes, kStoreAll,
     &GetChoice<BrushPaintMode, &BP::mode>, &SetChoice<BrushPaintMode, &BP::mode>},
    {P::Size, "size", DRAW_UI_TEXT("Draw::UiText", "Tamanho"), G::Pressure, K::Real, kMinBrushSizePx, kMaxBrushSizePx, kAllBrushModes,
     kStoreAll, &GetReal<&BP::size>, &SetReal<&BP::size>},
    {P::MinSize, "min_size", DRAW_UI_TEXT("Draw::UiText", "Tamanho Mínimo"), G::Pressure, K::Real, kUnitMin, kUnitMax, kAllBrushModes,
     kStoreAll, &GetReal<&BP::min_size_ratio>, &SetReal<&BP::min_size_ratio>},
    {P::Density, "density", DRAW_UI_TEXT("Draw::UiText", "Densidade / Tinta"), G::Pressure, K::Real, kUnitMin, kUnitMax, kAllBrushModes,
     kStoreAll, &GetReal<&BP::density>, &SetReal<&BP::density>},
    {P::MinDensity, "min_density", DRAW_UI_TEXT("Draw::UiText", "Densidade Mínima"), G::Pressure, K::Real, kUnitMin, kUnitMax,
     kAllBrushModes, kStoreAll, &GetReal<&BP::min_density_ratio>, &SetReal<&BP::min_density_ratio>},
    {P::Hardness, "hardness", DRAW_UI_TEXT("Draw::UiText", "Dureza da Borda"), G::Tip, K::Real, kUnitMin, kUnitMax, kAllBrushModes,
     kStoreAll, &GetReal<&BP::hardness>, &SetReal<&BP::hardness>},
    {P::Blend, "blend", DRAW_UI_TEXT("Draw::UiText", "Mistura de Cor"), G::Mixing, K::Real, kUnitMin, kUnitMax, kWetModes, kStoreAll,
     &GetReal<&BP::color_blending>, &SetReal<&BP::color_blending>},
    {P::Dilution, "dilution", DRAW_UI_TEXT("Draw::UiText", "Diluição"), G::Mixing, K::Real, kUnitMin, kUnitMax, kWetModes, kStoreAll,
     &GetReal<&BP::dilution>, &SetReal<&BP::dilution>},
    {P::Persistence, "persistence", DRAW_UI_TEXT("Draw::UiText", "Persistência"), G::Mixing, K::Real, kUnitMin, kUnitMax,
     kPersistenceModes, kStoreAll, &GetReal<&BP::persistence>, &SetReal<&BP::persistence>},
    {P::MixMode, "mix_mode", DRAW_UI_TEXT("Draw::UiText", "Tipo de Mistura"), G::Mixing, K::Choice, 0, kMaxMixMode, kMixModes, kStoreAll,
     &GetChoice<ColorMixMode, &BP::mix_mode>, &SetChoice<ColorMixMode, &BP::mix_mode>},
    {P::SmudgePaint, "smudge_paint", DRAW_UI_TEXT("Draw::UiText", "Tinta Própria (Borrão)"), G::Mixing, K::Real, kUnitMin, kUnitMax,
     kSmudgeOnly, kStoreAll, &GetReal<&BP::smudge_paint>, &SetReal<&BP::smudge_paint>},
    {P::SmudgeTipMix, "smudge_tip_mix", DRAW_UI_TEXT("Draw::UiText", "Mistura na Ponta (Borrão)"), G::Mixing, K::Real, kUnitMin,
     kUnitMax, kSmudgeOnly, kStoreShared, &GetReal<&BP::smudge_tip_mix>, &SetReal<&BP::smudge_tip_mix>},
    {P::Spacing, "spacing", DRAW_UI_TEXT("Draw::UiText", "Espaçamento"), G::Tip, K::Real, kMinBrushSpacing, kMaxBrushSpacing,
     kAllBrushModes, kStoreAll, &GetReal<&BP::spacing>, &SetReal<&BP::spacing>},
    {P::TipAngle, "tip_angle", DRAW_UI_TEXT("Draw::UiText", "Ângulo da Ponta"), G::Tip, K::Real, 0, kMaxTipAngleDeg, kAllBrushModes,
     kStoreAll, &GetReal<&BP::tip_angle_deg>, &SetReal<&BP::tip_angle_deg>},
    {P::FollowDirection, "follow_direction", DRAW_UI_TEXT("Draw::UiText", "Seguir Direção do Traço"), G::Tip, K::Toggle, 0, 1,
     kAllBrushModes, kStoreAll, &GetToggle<&BP::follow_direction>, &SetToggle<&BP::follow_direction>},
    {P::Roundness, "roundness", DRAW_UI_TEXT("Draw::UiText", "Achatamento"), G::Tip, K::Real, kMinBrushRoundness, kUnitMax,
     kAllBrushModes, kStoreAll, &GetReal<&BP::roundness>, &SetReal<&BP::roundness>},
    {P::Scatter, "scatter", DRAW_UI_TEXT("Draw::UiText", "Espalhamento"), G::Variation, K::Real, 0, kMaxScatterDiameters,
     kAllBrushModes, kStoreShared, &GetReal<&BP::scatter>, &SetReal<&BP::scatter>},
    {P::DabCount, "dab_count", DRAW_UI_TEXT("Draw::UiText", "Carimbos por Passo"), G::Variation, K::Integer, 1, kMaxDabCount,
     kAllBrushModes, kStoreShared, &GetInt<&BP::dab_count>, &SetInt<&BP::dab_count>},
    {P::SizeJitter, "size_jitter", DRAW_UI_TEXT("Draw::UiText", "Variação de Tamanho"), G::Variation, K::Real, kUnitMin, kUnitMax,
     kAllBrushModes, kStoreShared, &GetReal<&BP::size_jitter>, &SetReal<&BP::size_jitter>},
    {P::OpacityJitter, "opacity_jitter", DRAW_UI_TEXT("Draw::UiText", "Variação de Opacidade"), G::Variation, K::Real, kUnitMin,
     kUnitMax, kAllBrushModes, kStoreShared, &GetReal<&BP::opacity_jitter>, &SetReal<&BP::opacity_jitter>},
    {P::RotationJitter, "rotation_jitter", DRAW_UI_TEXT("Draw::UiText", "Variação de Rotação"), G::Variation, K::Real, 0,
     kMaxRotationJitterDeg, kAllBrushModes, kStoreShared, &GetReal<&BP::rotation_jitter_deg>,
     &SetReal<&BP::rotation_jitter_deg>},
    {P::Sketch, "sketch", DRAW_UI_TEXT("Draw::UiText", "Ligar aos Pontos Próximos"), G::Sketch, K::Toggle, 0, 1, kAllBrushModes,
     kStoreShared, &GetToggle<&BP::sketch>, &SetToggle<&BP::sketch>},
    {P::SketchLineWidth, "sketch_line_width", DRAW_UI_TEXT("Draw::UiText", "Espessura da Linha"), G::Sketch, K::Real, 1,
     kMaxSketchLineWidthPx, kAllBrushModes, kStoreShared, &GetReal<&BP::sketch_line_width>,
     &SetReal<&BP::sketch_line_width>},
    {P::SketchOffset, "sketch_offset", DRAW_UI_TEXT("Draw::UiText", "Recuo das Pontas"), G::Sketch, K::Real, kUnitMin, kUnitMax,
     kAllBrushModes, kStoreShared, &GetReal<&BP::sketch_offset>, &SetReal<&BP::sketch_offset>},
    {P::SketchDensity, "sketch_density", DRAW_UI_TEXT("Draw::UiText", "Densidade das Ligações"), G::Sketch, K::Real, kUnitMin, kUnitMax,
     kAllBrushModes, kStoreShared, &GetReal<&BP::sketch_density>, &SetReal<&BP::sketch_density>},
    {P::SketchMagnetify, "sketch_magnetify", DRAW_UI_TEXT("Draw::UiText", "Ligar até o Ponto Antigo"), G::Sketch, K::Toggle, 0, 1,
     kAllBrushModes, kStoreShared, &GetToggle<&BP::sketch_magnetify>, &SetToggle<&BP::sketch_magnetify>},
    {P::SketchLinkPrevious, "sketch_link_previous", DRAW_UI_TEXT("Draw::UiText", "Ligar ao Passo Anterior"), G::Sketch, K::Toggle, 0, 1,
     kAllBrushModes, kStoreShared, &GetToggle<&BP::sketch_link_previous>,
     &SetToggle<&BP::sketch_link_previous>},
    {P::TextureMode, "texture_mode", DRAW_UI_TEXT("Draw::UiText", "Modo da Textura"), G::Texture, K::Choice, 0, kMaxTextureMode,
     kAllBrushModes, kStoreShared, &GetChoice<BrushTextureMode, &BP::texture_mode>,
     &SetChoice<BrushTextureMode, &BP::texture_mode>},
    {P::TextureStrength, "texture_strength", DRAW_UI_TEXT("Draw::UiText", "Força da Textura"), G::Texture, K::Real, kUnitMin, kUnitMax,
     kAllBrushModes, kStoreAll, &GetReal<&BP::texture_strength>, &SetReal<&BP::texture_strength>},
    {P::TextureMinStrength, "texture_min_strength", DRAW_UI_TEXT("Draw::UiText", "Força sem Pressão"), G::Texture, K::Real, kUnitMin,
     kUnitMax, kAllBrushModes, kStoreShared, &GetReal<&BP::texture_min_strength_ratio>,
     &SetReal<&BP::texture_min_strength_ratio>},
    {P::Airbrush, "airbrush", DRAW_UI_TEXT("Draw::UiText", "Airbrush"), G::Airbrush, K::Toggle, 0, 1, kAllBrushModes, kStoreShared,
     &GetToggle<&BP::airbrush>, &SetToggle<&BP::airbrush>},
    {P::AirbrushRate, "airbrush_rate", DRAW_UI_TEXT("Draw::UiText", "Carimbos por Segundo"), G::Airbrush, K::Real, 1, kMaxAirbrushRate,
     kAllBrushModes, kStoreShared, &GetReal<&BP::airbrush_rate>, &SetReal<&BP::airbrush_rate>},
    // Fora do JSON dos presets: o estabilizador é da ferramenta, não do pincel salvo.
    {P::TipFrameOrder, "tip_frame_order", DRAW_UI_TEXT("Draw::UiText", "Ordem dos Quadros"), G::Tip, K::Choice, 0, kMaxTipFrameOrder,
     kAllBrushModes, kStoreShared, &GetChoice<TipFrameOrder, &BP::tip_frame_order>,
     &SetChoice<TipFrameOrder, &BP::tip_frame_order>},
    {P::Ribbon, "ribbon", DRAW_UI_TEXT("Draw::UiText", "Fita (imagem ao longo do traço)"), G::Ribbon, K::Toggle, 0, 1, kRibbonModes,
     kStoreShared, &GetToggle<&BP::ribbon>, &SetToggle<&BP::ribbon>},
    {P::RibbonScale, "ribbon_scale", DRAW_UI_TEXT("Draw::UiText", "Comprimento da Repetição"), G::Ribbon, K::Real, kMinRibbonScale,
     kMaxRibbonScale, kRibbonModes, kStoreShared, &GetReal<&BP::ribbon_scale>, &SetReal<&BP::ribbon_scale>},
    {P::TextureOffsetX, "texture_offset_x", DRAW_UI_TEXT("Draw::UiText", "Deslocamento da Textura X"), G::Texture, K::Integer, 0,
     kMaxTextureOffset, kAllBrushModes, kStoreShared, &GetInt<&BP::texture_offset_x>, &SetInt<&BP::texture_offset_x>},
    {P::TextureOffsetY, "texture_offset_y", DRAW_UI_TEXT("Draw::UiText", "Deslocamento da Textura Y"), G::Texture, K::Integer, 0,
     kMaxTextureOffset, kAllBrushModes, kStoreShared, &GetInt<&BP::texture_offset_y>, &SetInt<&BP::texture_offset_y>},
    {P::TexturePerDab, "texture_per_dab", DRAW_UI_TEXT("Draw::UiText", "Textura Presa ao Carimbo"), G::Texture, K::Toggle, 0, 1, kAllBrushModes,
     kStoreShared, &GetToggle<&BP::texture_per_dab>, &SetToggle<&BP::texture_per_dab>},
    {P::ColorHueJitter, "color_hue_jitter", DRAW_UI_TEXT("Draw::UiText", "Variação de Matiz"), G::Color, K::Real, 0, kMaxHueJitterDeg,
     kColorJitterModes, kStoreShared, &GetReal<&BP::color_hue_jitter_deg>, &SetReal<&BP::color_hue_jitter_deg>},
    {P::ColorSaturationJitter, "color_saturation_jitter", DRAW_UI_TEXT("Draw::UiText", "Variação de Saturação"), G::Color, K::Real, kUnitMin,
     kUnitMax, kColorJitterModes, kStoreShared, &GetReal<&BP::color_saturation_jitter>,
     &SetReal<&BP::color_saturation_jitter>},
    {P::ColorValueJitter, "color_value_jitter", DRAW_UI_TEXT("Draw::UiText", "Variação de Brilho"), G::Color, K::Real, kUnitMin, kUnitMax,
     kColorJitterModes, kStoreShared, &GetReal<&BP::color_value_jitter>, &SetReal<&BP::color_value_jitter>},
    {P::ColorJitterPerStroke, "color_jitter_per_stroke", DRAW_UI_TEXT("Draw::UiText", "Sortear uma Vez por Traço"), G::Color, K::Toggle, 0, 1,
     kColorJitterModes, kStoreShared, &GetToggle<&BP::color_jitter_per_stroke>,
     &SetToggle<&BP::color_jitter_per_stroke>},
    {P::Stabilizer, "stabilizer", DRAW_UI_TEXT("Draw::UiText", "Estabilizador"), G::Basic, K::Choice, 0, kMaxStabilizer, kAllBrushModes,
     kStoreCoop | kStoreToolState, &GetChoice<StabilizerLevel, &BP::stabilizer>,
     &SetChoice<StabilizerLevel, &BP::stabilizer>},
    // F21f: patch de tinta na ponta. Fica no JSON/coop (o painel da ferramenta não os mostra).
    {P::CarryInk, "carry_ink", DRAW_UI_TEXT("Draw::UiText", "Carregar Tinta (patch)"), G::Mixing, K::Toggle, 0, 1, kInkCarryModes,
     kStoreShared, &GetToggle<&BP::carry_ink>, &SetToggle<&BP::carry_ink>},
    {P::InkCharge, "ink_charge", DRAW_UI_TEXT("Draw::UiText", "Recarga da Tinta"), G::Mixing, K::Real, kUnitMin, kUnitMax, kInkCarryModes,
     kStoreShared, &GetReal<&BP::ink_charge>, &SetReal<&BP::ink_charge>},
    // F21g: cerdas — sub-carimbos com cor e carga próprias. 0 cerdas = o carimbo de antes.
    {P::BristleCount, "bristle_count", DRAW_UI_TEXT("Draw::UiText", "Cerdas (quantidade)"), G::Bristles, K::Integer, 0, kMaxBristles,
     kBristleModes, kStoreShared, &GetInt<&BP::bristle_count>, &SetInt<&BP::bristle_count>},
    {P::BristleSpread, "bristle_spread", DRAW_UI_TEXT("Draw::UiText", "Abertura das Cerdas"), G::Bristles, K::Real, kUnitMin, kUnitMax,
     kBristleModes, kStoreShared, &GetReal<&BP::bristle_spread>, &SetReal<&BP::bristle_spread>},
    {P::BristleWidth, "bristle_width", DRAW_UI_TEXT("Draw::UiText", "Espessura das Cerdas"), G::Bristles, K::Real, kMinBristleWidth,
     kMaxBristleWidth, kBristleModes, kStoreShared, &GetReal<&BP::bristle_width>,
     &SetReal<&BP::bristle_width>},
    {P::BristleTilt, "bristle_tilt", DRAW_UI_TEXT("Draw::UiText", "Cerdas Seguem a Inclinação"), G::Bristles, K::Real, kUnitMin, kUnitMax,
     kBristleModes, kStoreShared, &GetReal<&BP::bristle_tilt>, &SetReal<&BP::bristle_tilt>},
    // F21h — tinta molhada entre traços (mesmos modos do patch de tinta).
    {P::WetPaint, "wet_paint", DRAW_UI_TEXT("Draw::UiText", "Tinta Molhada"), G::Mixing, K::Toggle, 0, 1, kInkCarryModes,
     kStoreShared, &GetToggle<&BP::wet_paint>, &SetToggle<&BP::wet_paint>},
    {P::WetStrokes, "wet_strokes", DRAW_UI_TEXT("Draw::UiText", "Traços até Secar"), G::Mixing, K::Integer, kMinWetStrokes, kMaxWetStrokes,
     kInkCarryModes, kStoreShared, &GetInt<&BP::wet_strokes>, &SetInt<&BP::wet_strokes>},
    {P::DryPickup, "dry_pickup", DRAW_UI_TEXT("Draw::UiText", "Pega da Tinta Seca"), G::Mixing, K::Real, kUnitMin, kUnitMax, kInkCarryModes,
     kStoreShared, &GetReal<&BP::dry_pickup>, &SetReal<&BP::dry_pickup>},
    // Contorno do traço: cor própria, largura e dureza (a mesma classe do efeito de grupo).
    {P::BorderEnabled, "border_enabled", DRAW_UI_TEXT("Draw::UiText", "Contorno do Traço"), G::Border, K::Toggle, 0, 1, kBorderModes,
     kStoreShared, &GetBorderEnabled, &SetBorderEnabled},
    {P::BorderColor, "border_color", DRAW_UI_TEXT("Draw::UiText", "Cor do Contorno"), G::Border, K::Color, 0, kMaxPackedColor, kBorderModes,
     kStoreShared, &GetBorderColor, &SetBorderColor},
    {P::BorderWidth, "border_width", DRAW_UI_TEXT("Draw::UiText", "Largura do Contorno"), G::Border, K::Real, kMinBorderWidthPx,
     kMaxBorderWidthPx, kBorderModes, kStoreShared, &GetBorderWidth, &SetBorderWidth},
    {P::BorderHardness, "border_hardness", DRAW_UI_TEXT("Draw::UiText", "Dureza do Contorno"), G::Border, K::Real, kUnitMin, kUnitMax,
     kBorderModes, kStoreShared, &GetBorderHardness, &SetBorderHardness},
    {P::BorderOpacity, "border_opacity", DRAW_UI_TEXT("Draw::UiText", "Opacidade do Contorno"), G::Border, K::Real, kUnitMin, kUnitMax,
     kBorderModes, kStoreShared, &GetBorderOpacity, &SetBorderOpacity},
    // F65: o traço para nas linhas das camadas de referência.
    {P::StayInArea, "stay_in_area", DRAW_UI_TEXT("Draw::UiText", "Não Atravessar as Linhas"), G::Basic, K::Toggle, 0, 1,
     kAllBrushModes, kStoreAll, &GetToggle<&BP::stay_in_area>, &SetToggle<&BP::stay_in_area>},
    {P::AreaGap, "area_gap", DRAW_UI_TEXT("Draw::UiText", "Fechar Vãos da Linha (px)"), G::Basic, K::Integer, 0, kMaxAreaGapPx,
     kAllBrushModes, kStoreAll, &GetInt<&BP::area_gap_px>, &SetInt<&BP::area_gap_px>},
}};

constexpr bool EntriesInIdOrder() noexcept {
    for (size_t i = 0; i < kEntries.size(); ++i) {
        if (static_cast<size_t>(kEntries[i].pid) != i) {
            return false;
        }
    }
    return true;
}
static_assert(EntriesInIdOrder(), "kEntries precisa seguir a ordem de BrushParamId");

// O padrão vem de BrushParams{} (sem repetir valores aqui).
std::array<BrushParamDesc, kBrushParamCount> BuildCatalog() {
    const BrushParams defaults;
    std::array<BrushParamDesc, kBrushParamCount> out{};
    for (size_t i = 0; i < kEntries.size(); ++i) {
        const Entry& e = kEntries[i];
        out[i] = BrushParamDesc{e.pid, e.id, e.label, e.group, e.kind, e.min, e.max, e.get(defaults),
                                e.modes, e.stores, e.get, e.set, ChoicesFor(e.pid)};
    }
    return out;
}

} // namespace

std::string_view BrushParamGroupLabel(BrushParamGroup group) noexcept {
    switch (group) {
        case BrushParamGroup::Basic: return DRAW_UI_TEXT("Draw::UiText", "Básico");
        case BrushParamGroup::Pressure: return DRAW_UI_TEXT("Draw::UiText", "Tamanho e Densidade");
        case BrushParamGroup::Tip: return DRAW_UI_TEXT("Draw::UiText", "Ponta");
        case BrushParamGroup::Mixing: return DRAW_UI_TEXT("Draw::UiText", "Mistura de Cor");
        case BrushParamGroup::Variation: return DRAW_UI_TEXT("Draw::UiText", "Variação do Carimbo");
        case BrushParamGroup::Sketch: return DRAW_UI_TEXT("Draw::UiText", "Ligações (Sketch)");
        case BrushParamGroup::Texture: return DRAW_UI_TEXT("Draw::UiText", "Textura");
        case BrushParamGroup::Airbrush: return DRAW_UI_TEXT("Draw::UiText", "Airbrush");
        case BrushParamGroup::Ribbon: return DRAW_UI_TEXT("Draw::UiText", "Fita");
        case BrushParamGroup::Color: return DRAW_UI_TEXT("Draw::UiText", "Variação de Cor");
        case BrushParamGroup::Bristles: return DRAW_UI_TEXT("Draw::UiText", "Cerdas");
        case BrushParamGroup::Border: return DRAW_UI_TEXT("Draw::UiText", "Contorno do Traço");
    }
    return {};
}

double BrushParamDesc::Clamp(double value) const noexcept {
    return std::clamp(value, min, max);
}

std::span<const BrushParamDesc> BrushParamCatalog() noexcept {
    static const std::array<BrushParamDesc, kBrushParamCount> catalog = BuildCatalog();
    return catalog;
}

const BrushParamDesc& BrushParam(BrushParamId pid) noexcept {
    return BrushParamCatalog()[static_cast<size_t>(pid)];
}

const BrushParamDesc* FindBrushParam(std::string_view id) noexcept {
    for (const BrushParamDesc& desc : BrushParamCatalog()) {
        if (desc.id == id) {
            return &desc;
        }
    }
    return nullptr;
}

std::span<const BrushParamId> ToolPanelParamIds() noexcept {
    static constexpr BrushParamId kToolPanelParams[] = {
        BrushParamId::Size,       BrushParamId::MinSize,   BrushParamId::Density,
        BrushParamId::MinDensity, BrushParamId::Hardness,  BrushParamId::Spacing,
        BrushParamId::TipAngle,   BrushParamId::Blend,     BrushParamId::Dilution,
        BrushParamId::Persistence
    };
    return kToolPanelParams;
}

} // namespace Draw
