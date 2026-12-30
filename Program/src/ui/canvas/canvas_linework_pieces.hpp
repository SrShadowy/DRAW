#pragma once

#include "../../core/history/document_transaction.hpp"
#include "../../core/linework/linework_cut.hpp"
#include <vector>

namespace Draw {

// Traço que a borracha "só onde passar" já tocou neste gesto. Tudo se refaz a partir dele, para os
// cortes seguidos não irem somando erro nem nó.
struct LineworkEraseWork {
    LineworkStroke original;
    std::vector<CurveRange> erased;
    std::vector<LineworkStrokeId> pieces;   // na ordem do traço; o primeiro herdou o id
    bool pending = false;                   // o documento ainda não mostra `erased`
};

// Põe `pieces` no lugar do traço `id`: o primeiro herda o id e os outros entram logo acima dele, na mesma
// altura da ordem de pintura. Sem pedaços, o traço some. Devolve a área mudada.
[[nodiscard]] RectI ReplaceWithPieces(DocumentTransaction& tx, Layer& layer, LineworkStrokeId id,
                                      std::vector<LineworkStroke> pieces);

// A borracha andou de `from` até `to`: anota o que ela cobriu, sem mexer no documento.
void CollectErased(const LineworkModel& model, std::vector<LineworkEraseWork>& works, Vec2 from, Vec2 to,
                   double radius);

// Leva ao documento o que CollectErased anotou. Uma vez por quadro basta.
[[nodiscard]] RectI ApplyErased(DocumentTransaction& tx, Layer& layer, std::vector<LineworkEraseWork>& works);

} // namespace Draw
