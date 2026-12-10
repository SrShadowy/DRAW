#pragma once

#include "linework_model.hpp"
#include <optional>
#include <vector>

namespace Draw {

// Ponto capturado pela caneta durante um traço à mão livre (ferramenta Pen).
struct FreehandPoint {
    Vec2 position{0, 0};
    float pressure = kLineworkDefaultPressure;
};

// Converte o traço à mão livre em nós editáveis com Ramer-Douglas-Peucker: mantém as pontas e
// só os pontos que desviam mais que `tolerance_px` da reta entre os vizinhos mantidos. Cada nó
// herda a pressão do ponto original (limitada a [0, 2]). 1 ponto vira 1 nó (um pingo).
[[nodiscard]] std::vector<ControlNode> BuildNodesFromFreehand(const std::vector<FreehandPoint>& points,
                                                             float weight_px,
                                                             Color32 color,
                                                             double tolerance_px);

struct NodeHit {
    LineworkStrokeId stroke = kInvalidStrokeId;
    size_t node = 0;
    double distance = 0;
};

// Nó mais próximo de `pos` dentro de `max_distance`. Empate: o traço de cima (pintado por último).
[[nodiscard]] std::optional<NodeHit> FindNearestNode(const LineworkModel& model, Vec2 pos, double max_distance);

// Traço de cima cuja borda (curva amostrada + meia espessura) está a até `tolerance` de `pos`.
[[nodiscard]] std::optional<LineworkStrokeId> FindStrokeAt(const LineworkModel& model, Vec2 pos, double tolerance);

} // namespace Draw
