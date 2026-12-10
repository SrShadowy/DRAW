#pragma once

#include "brush_tip.hpp"
#include <memory>
#include <vector>

namespace Draw {

// Imagens de ponta geradas por código (sem arquivo), para os pincéis de exemplo e para a ponta e a
// textura procedurais do editor. Máscara 8 bits (255 = tinta), borda suavizada em 1 px.

// Faixa de renda para a fita: barra no topo, arcos pendurados (festonê) e um ilhós em cada arco.
// Sem costura na horizontal: o período divide a largura.
[[nodiscard]] std::shared_ptr<BrushTip> MakeLaceStrip(int width = 256, int height = 64);

// Elos de corrente: [0] elo de frente (anel oval), [1] elo de lado (barra). Em sequência e seguindo
// a direção do traço, alternam como uma corrente.
[[nodiscard]] std::vector<std::shared_ptr<BrushTip>> MakeChainLinks(int size = 96);

} // namespace Draw
