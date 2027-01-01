#pragma once

#include "brush_params.hpp"
#include "stroke_point.hpp"
#include "../core/base/types.hpp"
#include <cstddef>
#include <vector>

namespace Draw {

// Cópia de um traço: a mesma transformação linear (giro ou espelho) aplicada a cada ponto do
// original, em torno de um centro, e um deslocamento. É o que a simetria (F41e) pinta na tela e o que vai para a sala
// do Draw Coop (F41f): quem pinta e o anfitrião refazem o original e as cópias com este mesmo
// código, na mesma ordem (o original e depois cada cópia), e chegam aos mesmos pixels (I8).
struct StrokeCopy {
    double m00 = 1;
    double m01 = 0;
    double m10 = 0;
    double m11 = 1;
    bool reflects = false;
    double angle_rad = 0;   // giro da cópia; no espelho, o ângulo do eixo
    Vec2 offset{};          // espelho cuja linha não passa pelo centro das cópias (F41g); senão, zero

    [[nodiscard]] Vec2 Apply(Vec2 point, Vec2 center) const noexcept;
    // Direção da caneta (StrokePoint::azimuth) vista pela cópia.
    [[nodiscard]] double ApplyAzimuth(double azimuth_rad) const noexcept;
    // Ângulo da ponta do pincel na cópia. Com "seguir a direção" o motor já soma a direção do
    // movimento, que chega transformada; aqui entra só a parte fixa. A ponta não é espelhada como
    // imagem: ponta assimétrica sai girada, não refletida.
    [[nodiscard]] double ApplyTipAngleDeg(double tip_angle_deg, bool follows_direction) const noexcept;

    // O ponto do traço original como a cópia o recebe.
    [[nodiscard]] StrokePoint MapPoint(const StrokePoint& point, Vec2 center) const noexcept;
    // Os parâmetros do pincel da cópia: os do original, com a ponta no ângulo dela.
    [[nodiscard]] BrushParams MapParams(const BrushParams& params) const;
};

// Teto de cópias de um traço (o radial de 16 traços e o espelho livre de 8 linhas dão 15).
inline constexpr size_t kMaxStrokeCopies = 15;
// Coeficientes de um giro ou de um espelho nunca passam disto.
inline constexpr double kMaxStrokeCopyCoefficient = 1;
// O deslocamento é no máximo o dobro da distância entre a linha e o centro; com os dois dentro de
// um limite de coordenada, não passa de 4·√2 vezes esse limite.
inline constexpr double kMaxStrokeCopyOffsetFactor = 6;

// As cópias de um traço e o centro delas, em px de canvas (sem cópias = traço comum).
struct StrokeCopies {
    Vec2 center;
    std::vector<StrokeCopy> copies;
};

} // namespace Draw
