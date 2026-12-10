#pragma once

#include "brush_params.hpp"
#include "stroke_point.hpp"
#include <cstdint>

namespace Draw {

// F17 — variação de carimbo: espalhamento, carimbos por passo, tamanho, opacidade, rotação e quadro
// da ponta animada, sorteados por carimbo.
//
// Reprodutível (I8): o gerador é um SplitMix64 inteiro (mesmo resultado em qualquer CPU/compilador),
// semeado pelos bits do 1º ponto do traço. O mesmo traço — no undo, no replay, no host do coop —
// sorteia a mesma sequência. Cada carimbo consome SEMPRE os mesmos 5 sorteios, ligados ou não, para
// que mudar um parâmetro não embaralhe os outros.

// Pressão limitada a [0, 1] e diâmetro do passo por ela (antes da variação de tamanho).
[[nodiscard]] double ClampedPressure(double pressure) noexcept;
[[nodiscard]] double PressureDiameter(const BrushParams& params, double pressure) noexcept;
// Interpola entre `min_ratio` (pressão zero) e 1 (pressão cheia): o modelo de pressão do DRAW.
[[nodiscard]] double PressureRatio(double min_ratio, double pressure) noexcept;

class DabRng {
public:
    explicit DabRng(uint64_t seed = 0) noexcept : state_(seed) {}
    [[nodiscard]] uint64_t Next() noexcept;
    // [0, 1) com 53 bits.
    [[nodiscard]] double Unit() noexcept;

private:
    uint64_t state_;
};

[[nodiscard]] uint64_t StrokeSeed(const StrokePoint& first) noexcept;

struct DabVariation {
    Vec2 offset{};
    double size_scale = 1;
    double alpha_scale = 1;
    double angle_rad{};
    std::size_t frame = 0;
    // Bloco 4: deslocamento de cor deste carimbo (só com variação de cor por carimbo).
    bool has_color = false;
    double hue_deg{};
    double saturation{};
    double value{};
    // Bloco 5 (sensores): multiplicam a dureza e a força da textura deste carimbo.
    double hardness_scale = 1;
    double texture_scale = 1;
};

// Algum parâmetro de variação ligado? (Smudge nunca varia: o patch depende de continuidade.)
[[nodiscard]] bool HasDabVariation(const BrushParams& params) noexcept;
// Carimbos por passo, já limitado a [1, kMaxDabCount].
[[nodiscard]] int DabCountOf(const BrushParams& params) noexcept;
// Bloco 4: sorteia o deslocamento de cor (3 sorteios: matiz, saturação, brilho).
void DrawColorJitter(DabRng& rng, const BrushParams& params, DabVariation& v) noexcept;
// Sorteia um carimbo; `diameter` = diâmetro deste passo (o espalhamento é medido nele).
[[nodiscard]] DabVariation DrawDabVariation(DabRng& rng, const BrushParams& params, double diameter) noexcept;

} // namespace Draw
