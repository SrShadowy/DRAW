#pragma once

#include <cstdint>

namespace Draw {

// Constantes da matemática de pixel compartilhadas entre o carimbo do processador e o da placa
// (o GLSL é gerado a partir daqui em ui/brush_gpu/gpu_dab_shaders.hpp). Mudar uma curva ou um
// hash exige editar só este lugar; o shader acompanha.
inline constexpr float kSrgbByteMax = 255.0f;
inline constexpr double kChannelMax = 255.0;

// Curva de transferência sRGB (IEC 61966-2-1).
inline constexpr float kSrgbKnee = 0.04045f;
inline constexpr float kLinearKnee = 0.0031308f;
inline constexpr float kSrgbSlope = 12.92f;
inline constexpr float kSrgbOffset = 0.055f;
inline constexpr float kSrgbGamma = 2.4f;

// Dither determinístico por pixel e índice de carimbo (DabDitherUnit no motor, DitherUnit no shader).
inline constexpr uint32_t kDitherXStride = 0x1f1f1f1fu;
inline constexpr uint32_t kDitherYStride = 0x9e3779b9u;
inline constexpr uint32_t kDitherDabStride = 0x85ebca6bu;
inline constexpr uint32_t kDitherMixA = 0x7feb352du;
inline constexpr uint32_t kDitherMixB = 0x846ca68bu;
inline constexpr uint32_t kDitherLowMask16 = 0xFFFFu;
inline constexpr double kDitherUnitScale = 1.0 / 65536.0;
inline constexpr double kHalfUnit = 0.5;

// Limiares compartilhados com os descartes e a quantização do shader.
inline constexpr double kQuantizeExactEpsilon = 1e-5;
inline constexpr double kMinSignificantAlpha = 0.001;

// Desfoque (ApplyBlurPixel): o pixel pesa kBlurCenterWeight e cada um dos quatro vizinhos pesa 1
// (soma kBlurWeightSum); a taxa do carimbo é reduzida, e a do alfa ainda mais.
inline constexpr double kBlurCenterWeight = 2.0;
inline constexpr double kBlurWeightSum = 6.0;
inline constexpr double kBlurRateScale = 0.45;
inline constexpr double kBlurAlphaRateScale = 0.5;
inline constexpr double kMinCustomTipFalloff = 0.001;

} // namespace Draw
