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

// Distância de `p` ao segmento de reta ab.
[[nodiscard]] double DistanceToSegment(const Vec2& p, const Vec2& a, const Vec2& b) noexcept;

// O que a borracha de Linework apaga. Os valores vão para o disco: não renumerar.
enum class LineworkEraserMode : uint8_t {
    WholeStroke = 0,
    Segment,       // o trecho entre dois nós
    UnderCursor    // só onde ela passar
};
inline constexpr uint8_t kLineworkEraserModeCount = 3;
inline constexpr int kLineworkDefaultEraserSizePx = 12;
inline constexpr int kLineworkMinEraserSizePx = 1;
inline constexpr int kLineworkMaxEraserSizePx = 200;

struct LineworkEraserSettings {
    LineworkEraserMode mode = LineworkEraserMode::WholeStroke;
    int size_px = kLineworkDefaultEraserSizePx;   // diâmetro, no modo "só onde passar"

    bool operator==(const LineworkEraserSettings&) const = default;
};

// O outro modo, usado enquanto o Ctrl está apertado: o traço inteiro ou só onde passar.
[[nodiscard]] constexpr LineworkEraserMode OtherEraserMode(LineworkEraserMode mode) noexcept {
    return mode == LineworkEraserMode::WholeStroke ? LineworkEraserMode::UnderCursor : LineworkEraserMode::WholeStroke;
}

struct NodeHit {
    LineworkStrokeId stroke = kInvalidStrokeId;
    size_t node = 0;
    double distance = 0;
};

// Nó mais próximo de `pos` dentro de `max_distance`. Empate: o traço de cima (pintado por último).
[[nodiscard]] std::optional<NodeHit> FindNearestNode(const LineworkModel& model, Vec2 pos, double max_distance);

struct SegmentHit {
    LineworkStrokeId stroke = kInvalidStrokeId;
    size_t segment = 0;   // entre os nós segment e segment + 1 (ver SegmentCount); 0 num pingo
};

// Traço de cima ao alcance de `pos` (mesma folga de FindStrokeAt) e o trecho dele mais próximo.
[[nodiscard]] std::optional<SegmentHit> FindSegmentAt(const LineworkModel& model, Vec2 pos, double tolerance);

// O que sobra do traço sem o trecho `segment`: dois traços, um (trecho da ponta ou traço fechado,
// que abre) ou nenhum, sem mudar a forma do que fica (RemainingPieces). Os ids vêm vazios.
[[nodiscard]] std::vector<LineworkStroke> EraseSegment(const LineworkStroke& stroke, size_t segment);

// Traço de cima cuja borda (curva amostrada + meia espessura) está a até `tolerance` de `pos`.
[[nodiscard]] std::optional<LineworkStrokeId> FindStrokeAt(const LineworkModel& model, Vec2 pos, double tolerance);

} // namespace Draw
