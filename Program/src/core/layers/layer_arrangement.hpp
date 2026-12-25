#pragma once

#include "../canvas/canvas.hpp"
#include <vector>

namespace Draw {

// O lugar de cada camada na pilha, de baixo para cima, com a pasta em volta: o que muda ao arrastar uma
// linha do painel, e o que o desfazer devolve.
struct LayerPlace {
    int layer_id = 0;
    int parent_id = 0;
    [[nodiscard]] bool operator==(const LayerPlace&) const = default;
};
using LayerArrangement = std::vector<LayerPlace>;

[[nodiscard]] LayerArrangement CaptureArrangement(const Canvas& canvas);

// Não faz nada se as camadas do documento não forem as mesmas do arranjo.
void ApplyArrangement(Canvas& canvas, const LayerArrangement& arrangement);

// Destino de um arrastar: logo abaixo (ou acima) da camada em `anchor_idx`, dentro de `parent_id` (0 = raiz).
struct LayerDrop {
    int anchor_idx = 0;
    bool below = false;
    int parent_id = 0;
};

// Leva as camadas para o destino, juntas e na ordem em que estão. A pasta leva tudo o que tem dentro,
// subpastas incluídas. false = nada mudou (já estava lá, ou a pasta iria para dentro dela mesma).
bool MoveLayersTo(Canvas& canvas, const std::vector<int>& layer_ids, const LayerDrop& drop);

// Uma posição para cima ou para baixo, sem trocar de pasta: a camada (ou a pasta com o que tem dentro)
// passa por uma vizinha só.
bool StepLayer(Canvas& canvas, int layer_id, bool up);

} // namespace Draw
