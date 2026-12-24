#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/history/history_manager.hpp"
#include "../core/base/ui_text_mark.hpp"
#include <vector>

namespace Draw {

enum class MergeScope : uint8_t {
    Visible,   // Mesclar visíveis: junta o que aparece; o que está oculto continua onde estava
    Flatten    // Achatar imagem: junta o que aparece e descarta o resto; sobra uma camada só
};

inline constexpr char kMergedLayerName[] = DRAW_UI_TEXT("Draw::UiText", "Mesclado");
inline constexpr char kFlattenedLayerName[] = DRAW_UI_TEXT("Draw::UiText", "Achatado");

// F52 — junta as camadas que aparecem (elas e todas as pastas acima visíveis) numa camada raster
// nova, no topo da pilha, com os mesmos pixels que o compositor mostra para esse conjunto, sem o
// papel: modos de mesclagem, opacidade, recorte, máscaras e grupos entram no resultado, e camada
// Linework vira pixels. As camadas de origem saem, assim como as pastas que ficaram vazias.
// Com `history`, a operação inteira é UM passo de desfazer. Devolve false se não há o que juntar
// (menos de duas camadas à mostra e, em Flatten, nada para descartar).
bool MergeLayers(Canvas& canvas, HistoryManager* history, MergeScope scope);

// F52/coop — as camadas que MergeLayers tiraria do documento (as de origem e as pastas que ficariam
// vazias; ao achatar, todas), sem mudar nada. A sala só aceita se quem pede pode editar todas elas.
[[nodiscard]] std::vector<int> MergeConsumedLayerIds(const Canvas& canvas, MergeScope scope);

} // namespace Draw
