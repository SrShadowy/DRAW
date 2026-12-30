#pragma once

#include "linework_model.hpp"
#include <cstddef>
#include <optional>
#include <vector>

namespace Draw {

// Cortar e acrescentar nó no meio do traço sem mudar a forma dele. Um ponto do traço é um parâmetro: a
// parte inteira é o segmento e a fração é o quanto se andou nele (2,5 = meio do caminho entre os nós 2 e 3).

// Sobra de corte mais curta que isto some junto.
inline constexpr double kLineworkMinPiecePx = 1;

struct CurveRange {
    double from = 0;
    double to = 0;
};

// Trechos do traço cuja tinta encosta na borracha: um disco de raio `radius` que andou de `from` até `to`.
// Num pingo (um nó só), [0, 0].
[[nodiscard]] std::vector<CurveRange> RangesUnderBrush(const LineworkStroke& stroke, Vec2 from, Vec2 to,
                                                       double radius);

// Junta `added` em `ranges`, que fica em ordem e sem trechos encostados.
void MergeRanges(std::vector<CurveRange>& ranges, const std::vector<CurveRange>& added);

// O que sobra do traço sem os trechos `erased` (em ordem, sem se encostarem), na ordem do traço. O fechado
// abre. Cada pedaço desenha a mesma curva de antes. Os ids vêm vazios.
[[nodiscard]] std::vector<LineworkStroke> RemainingPieces(const LineworkStroke& stroke,
                                                          const std::vector<CurveRange>& erased);

struct CurveHit {
    LineworkStrokeId stroke = kInvalidStrokeId;
    double param = 0;
    Vec2 position;
};

// Ponto da curva mais perto de `pos` no traço de cima ao alcance (mesma folga de FindStrokeAt).
[[nodiscard]] std::optional<CurveHit> FindCurvePoint(const LineworkModel& model, Vec2 pos, double tolerance);

struct NodeInsertion {
    LineworkStroke stroke;
    size_t node = 0;   // o nó novo
};

// O traço com um nó a mais em `param`, com a mesma forma.
[[nodiscard]] NodeInsertion InsertNodeAt(const LineworkStroke& stroke, double param);

// O traço sem o nó. Tirar o nó que InsertNodeAt acabou de pôr devolve o traço de antes.
[[nodiscard]] LineworkStroke WithoutNode(const LineworkStroke& stroke, size_t node);

} // namespace Draw
