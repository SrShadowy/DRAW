#pragma once

#include "linework_history.hpp"
#include <functional>
#include <vector>

namespace Draw {

// Mover e transformar uma camada Linework: o gesto age nos nós, e os pixels são refeitos deles no
// fim (sem reamostrar imagem, então nada borra).

[[nodiscard]] std::vector<LineworkStrokeId> AllStrokeIds(const LineworkModel& model);

// União dos bounds dos traços `ids`.
[[nodiscard]] RectI BoundsOfStrokes(const LineworkModel& model, const std::vector<LineworkStrokeId>& ids);

// Cópia do modelo só com os traços `ids` (keep = true) ou com todos menos eles, na mesma ordem.
[[nodiscard]] LineworkModel FilterStrokes(const LineworkModel& model, const std::vector<LineworkStrokeId>& ids,
                                          bool keep);

// Passa cada nó dos traços `ids` por `map` e refaz os pixels uma vez só. O traço que ficaria
// inválido (nó no infinito) continua como estava. `limits`: até onde pintar (LineworkPaintLimits).
// Devolve o registro para o histórico; `dirty` recebe a área mudada.
LineworkChangeLog MapLineworkStrokes(Layer& layer, const std::vector<LineworkStrokeId>& ids,
                                     const std::function<void(ControlNode&)>& map, const RectI& limits,
                                     RectI* dirty = nullptr);

} // namespace Draw
