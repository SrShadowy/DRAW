#pragma once

#include "brush_params.hpp"
#include <cstdint>
#include <span>
#include <string_view>

namespace Draw {

// F21a — catálogo dos parâmetros do pincel: UMA declaração por parâmetro (id estável, nome, grupo,
// tipo, faixa, padrão, modos em que vale e formatos que o guardam). Quem lê ou grava parâmetros
// (JSON dos presets, estado da ferramenta, editor) percorre o catálogo em vez de repetir a lista.
// O coop mantém o formato binário (protocolo); o teste do catálogo exige que todo parâmetro marcado
// como `kStoreCoop` faça ida e volta, para nenhum parâmetro novo ficar de fora.

// Ordem = ordem do catálogo = ordem das chaves no JSON dos presets (a gravação sai igual byte a byte).
enum class BrushParamId : uint8_t {
    Mode,
    Size,
    MinSize,
    Density,
    MinDensity,
    Hardness,
    Blend,
    Dilution,
    Persistence,
    MixMode,
    SmudgePaint,
    SmudgeTipMix,
    Spacing,
    TipAngle,
    FollowDirection,
    Roundness,
    Scatter,
    DabCount,
    SizeJitter,
    OpacityJitter,
    RotationJitter,
    Sketch,
    SketchLineWidth,
    SketchOffset,
    SketchDensity,
    SketchMagnetify,
    SketchLinkPrevious,
    TextureMode,
    TextureStrength,
    TextureMinStrength,
    Airbrush,
    AirbrushRate,
    TipFrameOrder,
    Ribbon,
    RibbonScale,
    TextureOffsetX,
    TextureOffsetY,
    TexturePerDab,
    ColorHueJitter,
    ColorSaturationJitter,
    ColorValueJitter,
    ColorJitterPerStroke,
    Stabilizer,
    CarryInk,
    InkCharge,
    BristleCount,
    BristleSpread,
    BristleWidth,
    BristleTilt,
    WetPaint,
    WetStrokes,
    DryPickup,
    BorderEnabled,
    BorderColor,
    BorderWidth,
    BorderHardness,
    BorderOpacity,
    StayInArea,
    AreaGap,
    Count
};

inline constexpr size_t kBrushParamCount = static_cast<size_t>(BrushParamId::Count);

// Como o valor é lido e gravado (o catálogo passa tudo como double).
enum class BrushParamKind : uint8_t {
    Real,      // double
    Integer,   // int
    Toggle,    // bool (0 ou 1)
    Choice,    // enum: inteiro em [min, max]
    Color      // Color32 empacotado num uint32 (armazenado como double nos formatos)
};

// Seções do editor (F21c).
enum class BrushParamGroup : uint8_t {
    Basic,       // modo e estabilizador
    Pressure,    // tamanho e densidade, com o mínimo pela pressão
    Tip,         // forma da ponta e espaçamento
    Mixing,      // mistura de cor e tinta própria
    Variation,   // variação de carimbo (F17)
    Sketch,      // ligações (F18)
    Texture,     // textura de padrão (F19)
    Airbrush,    // carimbar com o tempo (F19)
    Ribbon,      // fita: imagem dobrada ao longo do traço (editor, bloco 7)
    Color,       // variação de cor por carimbo ou traço (editor, bloco 4)
    Bristles,    // cerdas: sub-carimbos com cor e carga próprias (F21g)
    Border       // contorno do traço: cor própria, largura e dureza
};

// Formatos que guardam o parâmetro (bits).
using BrushParamStores = uint8_t;
inline constexpr BrushParamStores kStorePresetJson = 1;   // brush_preset_json.cpp
inline constexpr BrushParamStores kStoreCoop = 2;         // net/coop_brush_wire.cpp
inline constexpr BrushParamStores kStoreToolState = 4;    // io/brush_state_store (registro compacto)

// Modos do pincel em que o parâmetro tem efeito (bit = BrushPaintMode).
using BrushModeMask = uint16_t;
[[nodiscard]] constexpr BrushModeMask BrushModeBit(BrushPaintMode mode) noexcept {
    return static_cast<BrushModeMask>(1u << static_cast<unsigned>(mode));
}
inline constexpr BrushModeMask kAllBrushModes =
    static_cast<BrushModeMask>((1u << (static_cast<unsigned>(BrushPaintMode::Smudge) + 1)) - 1);

// Faixas que não são 0..1 nem tetos já nomeados em brush_params.hpp. São as do estado salvo
// (ApplyToBrushParams), que agora as lê daqui.
inline constexpr double kMinBrushSizePx = 0.5;
inline constexpr double kMaxBrushSizePx = 5000;
inline constexpr double kMinBrushSpacing = 0.01;
inline constexpr double kMinBrushRoundness = 0.1;
inline constexpr double kMaxTipAngleDeg = 360;

struct BrushParamDesc {
    BrushParamId pid;
    std::string_view id;      // chave estável (JSON e formatos futuros): NUNCA renomear
    std::string_view label;   // nome no editor
    BrushParamGroup group;
    BrushParamKind kind;
    double min;               // faixa válida (inclusive)
    double max;
    double def;               // valor de BrushParams{}
    BrushModeMask modes;
    BrushParamStores stores;
    double (*get)(const BrushParams&) noexcept;
    void (*set)(BrushParams&, double) noexcept;
    // Escolha (enum): nome de cada valor, do `min` ao `max`. Vazio = sem nomes (o editor mostra o número).
    std::span<const std::string_view> choices;

    [[nodiscard]] bool AppliesTo(BrushPaintMode mode) const noexcept {
        return (modes & BrushModeBit(mode)) != 0;
    }
    [[nodiscard]] bool InRange(double value) const noexcept { return value >= min && value <= max; }
    [[nodiscard]] double Clamp(double value) const noexcept;
};

// Nome da seção no editor.
[[nodiscard]] std::string_view BrushParamGroupLabel(BrushParamGroup group) noexcept;

// Todos os parâmetros, na ordem de BrushParamId.
[[nodiscard]] std::span<const BrushParamDesc> BrushParamCatalog() noexcept;
// F21c: parâmetros que o painel da ferramenta mostra, na ordem do painel. O editor de pincel usa a
// mesma lista para escolher quais aparecem em cada pincel.
[[nodiscard]] std::span<const BrushParamId> ToolPanelParamIds() noexcept;
[[nodiscard]] const BrushParamDesc& BrushParam(BrushParamId pid) noexcept;
// Pelo id estável; nullptr se não existe.
[[nodiscard]] const BrushParamDesc* FindBrushParam(std::string_view id) noexcept;

} // namespace Draw
