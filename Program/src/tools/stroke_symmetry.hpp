#pragma once

#include "../brush/stroke_copy.hpp"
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
    FreeLines,   // espelho livre: N linhas de espelho pelo centro, em qualquer ângulo
    LooseLines   // linhas soltas (F41g): cada uma com seu lugar e ângulo, copiando só o original
};

// Radial: total de traços (o original mais as cópias).
inline constexpr int kMinRadialCount = 2;
inline constexpr int kMaxRadialCount = 16;
inline constexpr int kDefaultRadialCount = 6;
// Espelho livre: quantas linhas de espelho passam pelo centro (1 = um espelho só).
inline constexpr int kMinFreeLineCount = 1;
inline constexpr int kMaxFreeLineCount = 8;

// Linhas soltas: cada uma é uma cópia do traço.
inline constexpr size_t kMaxLooseLines = kMaxStrokeCopies;

// Uma linha de espelho solta: passa por `at` no ângulo `angle_rad`.
struct MirrorLine {
    Vec2 at;
    double angle_rad = kPi / 2;

    [[nodiscard]] double DistanceTo(Vec2 p) const noexcept;
};

struct SymmetrySettings {
    SymmetryMode mode = SymmetryMode::Off;
    int radial_count = kDefaultRadialCount;
    Vec2 center;   // px de canvas
    // Espelho livre: ângulo da primeira linha (as outras se espalham por igual) e quantas são.
    // De fábrica uma linha em pé, como o espelho esquerda ↔ direita.
    int line_count = kMinFreeLineCount;
    double axis_angle_rad = kPi * 0.5;
    std::vector<MirrorLine> loose_lines{};

    // Ângulo de cada linha do espelho livre (só faz sentido nesse modo).
    [[nodiscard]] double LineAngle(int index) const noexcept;
};

// Uma cópia do traço: transformação linear em torno do centro (giro ou espelho). O tipo é do motor
// (`brush/stroke_copy.hpp`), porque o anfitrião do Draw Coop refaz as cópias com ele (F41f).
using SymmetryCopy = StrokeCopy;
static_assert(kMaxRadialCount - 1 <= static_cast<int>(kMaxStrokeCopies) &&
              2 * kMaxFreeLineCount - 1 <= static_cast<int>(kMaxStrokeCopies),
              "o modo com mais copias precisa caber no teto do traco");

// As cópias além do traço original (vazio = sem simetria). Eixos alinhados e quartos de volta usam
// coeficientes exatos (0 e ±1), sem erro de seno e cosseno.
[[nodiscard]] std::vector<SymmetryCopy> SymmetryCopies(const SymmetrySettings& settings);

[[nodiscard]] int ClampRadialCount(int count) noexcept;
[[nodiscard]] int ClampFreeLineCount(int count) noexcept;

} // namespace Draw
