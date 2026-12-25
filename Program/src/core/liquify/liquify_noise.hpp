#pragma once

#include "../base/types.hpp"
#include <cstdint>

namespace Draw {

// Ruído preso ao canvas para o liquify (Cristais e Distorção). O valor depende só da posição, em
// contas inteiras e básicas: o mesmo gesto dá o mesmo campo em qualquer máquina.

// O caco (célula de borda irregular) em que um ponto cai: todos os pontos do mesmo caco recebem os
// mesmos valores.
struct LiquifyShard {
    double push = 0;   // 0 a 1: quanto este caco anda para fora
    Vec2 lean;         // -1 a 1 por eixo: para onde ele pende
};
[[nodiscard]] LiquifyShard LiquifyShardAt(Vec2 pos, double shard_px) noexcept;

// Ondulação contínua, de -1 a 1 por eixo, com uma variação a cada `period_px`.
[[nodiscard]] Vec2 LiquifyWaveAt(Vec2 pos, double period_px) noexcept;

} // namespace Draw
