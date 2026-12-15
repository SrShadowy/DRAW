#pragma once

#include "../core/base/types.hpp"
#include <cstdint>
#include <vector>

namespace Draw {

// F41e — simetria do traço: espelho e radial. Modelo puro, sem Qt. Cada cópia é um traço de
// verdade, com o próprio estado no motor, alimentado com os pontos do original transformados em
// torno do centro. A simetria é da vista (I7): não entra no documento.

// O valor numérico aparece no painel (dado do combo); só acrescentar no fim.
enum class SymmetryMode : uint8_t {
    Off = 0,
    LeftRight,   // espelho num eixo vertical
    TopBottom,   // espelho num eixo horizontal
    Quadrants,   // os dois espelhos: quatro traços
    Radial,      // N traços girados em volta do centro
    FreeLines    // espelho livre: N linhas de espelho pelo centro, em qualquer ângulo
};

// Radial: total de traços (o original mais as cópias).
inline constexpr int kMinRadialCount = 2;
inline constexpr int kMaxRadialCount = 16;
inline constexpr int kDefaultRadialCount = 6;
// Espelho livre: quantas linhas de espelho passam pelo centro (1 = um espelho só).
inline constexpr int kMinFreeLineCount = 1;
inline constexpr int kMaxFreeLineCount = 8;

struct SymmetrySettings {
    SymmetryMode mode = SymmetryMode::Off;
    int radial_count = kDefaultRadialCount;
    Vec2 center;   // px de canvas
    // Espelho livre: ângulo da primeira linha (as outras se espalham por igual) e quantas são.
    // De fábrica uma linha em pé, como o espelho esquerda ↔ direita.
    int line_count = kMinFreeLineCount;
    double axis_angle_rad = kPi * 0.5;

    // Ângulo de cada linha do espelho livre (só faz sentido nesse modo).
    [[nodiscard]] double LineAngle(int index) const noexcept;
};

// Uma cópia do traço: transformação linear em torno do centro (giro ou espelho).
struct SymmetryCopy {
    double m00 = 1;
    double m01 = 0;
    double m10 = 0;
    double m11 = 1;
    bool reflects = false;
    double angle_rad = 0;   // giro da cópia; no espelho, o ângulo do eixo

    [[nodiscard]] Vec2 Apply(Vec2 point, Vec2 center) const noexcept;
    // Direção da caneta (StrokePoint::azimuth) vista pela cópia.
    [[nodiscard]] double ApplyAzimuth(double azimuth_rad) const noexcept;
    // Ângulo da ponta do pincel na cópia. Com "seguir a direção" o motor já soma a direção do
    // movimento, que chega transformada; aqui entra só a parte fixa. A ponta não é espelhada como
    // imagem: ponta assimétrica sai girada, não refletida.
    [[nodiscard]] double ApplyTipAngleDeg(double tip_angle_deg, bool follows_direction) const noexcept;
};

// As cópias além do traço original (vazio = sem simetria). Eixos alinhados e quartos de volta usam
// coeficientes exatos (0 e ±1), sem erro de seno e cosseno.
[[nodiscard]] std::vector<SymmetryCopy> SymmetryCopies(const SymmetrySettings& settings);

[[nodiscard]] int ClampRadialCount(int count) noexcept;
[[nodiscard]] int ClampFreeLineCount(int count) noexcept;

} // namespace Draw
