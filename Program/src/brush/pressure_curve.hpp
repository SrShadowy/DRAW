#pragma once

#include "brush_sensors.hpp"

#include <vector>

namespace Draw {

// F49 — curva de pressão da mesa: uma só, para todos os pincéis e todas as mesas. Ajusta a pressão
// crua da caneta antes de ela virar StrokePoint, então motor, gravação e coop recebem o ponto já
// ajustado (I8). A curva é a mesma dos sensores do pincel (linear por partes, de 2 a
// kMaxCurvePoints pontos), com as pontas presas em x = 0 e x = 1. De fábrica é a reta y = x e a
// pressão passa sem conta nenhuma (os mesmos pixels de antes da F49).

[[nodiscard]] std::vector<CurvePoint> DefaultPressureCurve();
[[nodiscard]] bool IsDefaultPressureCurve(const std::vector<CurvePoint>& curve) noexcept;
// 2 a kMaxCurvePoints pontos em [0, 1], x crescente, primeiro x = 0 e último x = 1.
[[nodiscard]] bool IsValidPressureCurve(const std::vector<CurvePoint>& curve) noexcept;
// Curva de fábrica devolve `pressure` intacta; as outras avaliam a curva (resultado em [0, 1]).
[[nodiscard]] double ApplyPressureCurve(const std::vector<CurvePoint>& curve, double pressure) noexcept;

// Pontos de partida para a página de Preferências.
enum class PressurePreset {
    Linear,   // a de fábrica
    Soft,     // pouca força já dá traço cheio
    Firm      // precisa apertar mais para engrossar
};
[[nodiscard]] std::vector<CurvePoint> PressurePresetCurve(PressurePreset preset);

} // namespace Draw
