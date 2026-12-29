#pragma once

#include "brush_params.hpp"
#include <cstdint>

namespace Draw {

class Canvas;
class Layer;

// Tudo que um traço pode exigir de quem faz a conta por pixel do carimbo. O motor diz o que o traço
// usa (StrokeRequirements) e o acelerador diz o que sabe fazer (DabAccelerator::Capabilities): o
// traço só sai do processador se tudo que ele usa estiver declarado. **Ausência = não suportado =
// processador**: recurso novo do pincel entra aqui como requisito e fica no processador até algum
// acelerador declarar que o faz e ter teste que o prove.
enum class DabFeature : uint64_t {
    // Modo de pintura (um por traço).
    ModeColor = uint64_t{1} << 0,
    ModeBrush = uint64_t{1} << 1,
    ModeWaterColor = uint64_t{1} << 2,
    ModeMarker = uint64_t{1} << 3,
    ModeBinaryPen = uint64_t{1} << 4,
    ModeEraser = uint64_t{1} << 5,
    ModeBlur = uint64_t{1} << 6,
    SmudgePlain = uint64_t{1} << 7,      // dedo com o acumulador simples (sem mistura nem tinta)
    SmudgeMixPatch = uint64_t{1} << 8,   // dedo com patch de mistura
    // Espaço de mistura fora do sRGB direto.
    MixPerceptual = uint64_t{1} << 9,
    MixPigment = uint64_t{1} << 10,
    // Ponta e textura.
    CustomTip = uint64_t{1} << 11,
    TipFrames = uint64_t{1} << 12,       // ponta animada (mais de um quadro)
    Texture = uint64_t{1} << 13,
    DabVariation = uint64_t{1} << 14,    // espalhamento e sorteios por carimbo
    // Extras do pincel.
    PaintLoad = uint64_t{1} << 15,       // dedo com tinta própria
    TipMix = uint64_t{1} << 16,          // mistura dentro da ponta
    CarryInk = uint64_t{1} << 17,        // pincel que carrega tinta
    WetPaint = uint64_t{1} << 18,
    Bristles = uint64_t{1} << 19,
    Ribbon = uint64_t{1} << 20,
    Border = uint64_t{1} << 21,
    Sketch = uint64_t{1} << 22,
    // Alvo do traço.
    Selection = uint64_t{1} << 23,
    LockedAlpha = uint64_t{1} << 24,
    MaskTarget = uint64_t{1} << 25,
    // Contexto que quem começa o traço informa (o motor não sabe dele sozinho).
    MirroredCopies = uint64_t{1} << 26,  // simetria: outros motores escrevem na mesma camada
    RoomSession = uint64_t{1} << 27,     // sala: o resultado tem de ser o do anfitrião
    ClosedArea = uint64_t{1} << 28       // F65: preso à área onde o traço começou
};

// Conjunto de DabFeature.
using DabFeatures = uint64_t;
inline constexpr int kDabFeatureCount = 29;

[[nodiscard]] constexpr DabFeatures operator|(DabFeature a, DabFeature b) noexcept {
    return static_cast<DabFeatures>(a) | static_cast<DabFeatures>(b);
}
[[nodiscard]] constexpr DabFeatures operator|(DabFeatures set, DabFeature feature) noexcept {
    return set | static_cast<DabFeatures>(feature);
}
[[nodiscard]] constexpr bool HasFeature(DabFeatures set, DabFeature feature) noexcept {
    return (set & static_cast<DabFeatures>(feature)) != 0;
}

// O que o traço que vai começar usa. `context` é o que só quem chama sabe (simetria, sala).
[[nodiscard]] DabFeatures StrokeRequirements(const BrushParams& params, const Canvas& canvas, const Layer& layer,
                                             bool paints_mask, DabFeatures context) noexcept;

// Nome curto, para diagnóstico, do primeiro recurso de `missing` (o de bit mais baixo); "" se vazio.
[[nodiscard]] const char* FirstFeatureName(DabFeatures missing) noexcept;

} // namespace Draw
