#pragma once

#include "liquify_field.hpp"
#include "../selection/selection.hpp"
#include "../tiles/sparse_grid.hpp"
#include <cstdint>
#include <span>

namespace Draw {

// F22 — reamostragem do liquify: desenha uma grade a partir do ORIGINAL deslocado pelo campo.
// Cada pixel de saída depende só do original e do campo naquele ponto, então refazer uma área dá
// sempre o mesmo resultado, não importa quantas vezes nem em que ordem.

// Passos por pixel da posição de leitura (8 bits de fração) e o peso total dos quatro vizinhos.
inline constexpr int32_t kLiquifySubpixelShift = 8;
inline constexpr int32_t kLiquifySubpixelOne = 1 << kLiquifySubpixelShift;
inline constexpr int32_t kLiquifySubpixelMask = kLiquifySubpixelOne - 1;
inline constexpr int32_t kLiquifyWeightShift = 2 * kLiquifySubpixelShift;
inline constexpr uint32_t kLiquifyWeightHalf = 1u << (kLiquifyWeightShift - 1);

enum class LiquifySampling : uint8_t {
    // Média dos quatro vizinhos com a cor pesada pelo alfa (I9: a grade continua guardando cor
    // sem pré-multiplicar; a conta pré-multiplica só para interpolar, e por isso não cria halo).
    Bilinear,
    // O pixel mais próximo, sem misturar. Para planos em que a célula não é cor (umidade: os três
    // canais guardam um relógio, que não se interpola).
    Nearest
};

struct LiquifyWarpOptions {
    LiquifySampling sampling = LiquifySampling::Bilinear;
    // Transparência bloqueada: o alfa de cada pixel fica o do original; só a cor se move.
    bool lock_alpha = false;
    // Fora da seleção o pixel fica o do original. Nulo ou sem seleção = tudo.
    const Selection* selection = nullptr;
    // Nada é escrito fora desta área (os limites do canvas).
    RectI clip;
};

// Redesenha em `dest` a área `area` (px de canvas) de `source` deslocada por `field`. Cria em
// `dest` os ladrilhos que precisar; onde não há o que desenhar nem o que apagar, não cria nada.
void WarpLiquifyArea(const SparseGrid& source, const LiquifyField& field, const RectI& area,
                     const LiquifyWarpOptions& options, SparseGrid& dest);

// Várias grades na mesma área e com o mesmo campo (as camadas de uma sessão e os planos de cada
// uma), de uma vez: o campo de cada ladrilho é lido uma vez só e os ladrilhos são repartidos entre
// threads. Mesmo resultado de chamar WarpLiquifyArea grade por grade.
struct LiquifyWarpPass {
    const SparseGrid* source = nullptr;
    SparseGrid* dest = nullptr;
    LiquifyWarpOptions options;
};
void WarpLiquifyAreas(const LiquifyField& field, const RectI& area, std::span<const LiquifyWarpPass> passes);

// O ladrilho (tx, ty) inteiro, desenhado num ladrilho solto. Parte de `out` transparente; o que
// fica fora de `options.clip` continua igual ao original. Devolve false se o resultado é todo
// transparente.
bool WarpLiquifyTile(const SparseGrid& source, const LiquifyField& field, int32_t tx, int32_t ty,
                     const LiquifyWarpOptions& options, Tile& out);

} // namespace Draw
