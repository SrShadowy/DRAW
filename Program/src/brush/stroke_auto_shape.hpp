#pragma once

#include "../core/base/types.hpp"
#include "stroke_point.hpp"
#include <cstddef>
#include <span>
#include <vector>

namespace Draw {

// F26 — forma automática. Segurar a caneta parada no fim do traço troca o traço livre pela forma que
// ele parece: reta, elipse, círculo, retângulo, quadrado, triângulo ou quadrilátero (perspectiva).
// O tempo parado vem do `timestamp` dos eventos (o soltar menos a chegada ao ponto final), nunca do
// relógio (I8): o mesmo traço gravado decide sempre igual.

inline constexpr int kDefaultAutoShapeHoldMs = 600;
inline constexpr int kMinAutoShapeHoldMs = 200;
inline constexpr int kMaxAutoShapeHoldMs = 3000;

struct AutoShapeSettings {
    bool enabled = true;
    int hold_ms = kDefaultAutoShapeHoldMs;

    bool operator==(const AutoShapeSettings&) const = default;
};

enum class AutoShapeKind : uint8_t {
    None,
    Line,
    Ellipse,
    Circle,
    Rectangle,
    Square,
    Triangle,
    Quadrilateral   // quatro lados livres: quadrado/retângulo em perspectiva, paralelogramo
};

struct AutoShape {
    AutoShapeKind kind = AutoShapeKind::None;
    // Caminho a desenhar (pontos do canvas a cada ~kAutoShapeStepPx). Formas fechadas terminam no
    // ponto inicial e começam perto de onde o traço começou, no mesmo sentido dele.
    std::vector<Vec2> path;
};

// Pontos parados no fim do traço: o primeiro índice da cauda (todos a até `radius_px` do último
// ponto) e há quanto tempo a caneta chegou lá no momento de soltar (`release_ms`). Sem tempos
// válidos, 0.
struct HeldTail {
    size_t begin = 0;
    double held_ms = 0;
};
[[nodiscard]] HeldTail FindHeldTail(std::span<const StrokePoint> points, double release_ms, double radius_px);

// Reconhece a forma do caminho (sem a cauda parada). Nada parecido: kind = None.
[[nodiscard]] AutoShape RecognizeAutoShape(std::span<const Vec2> path);

} // namespace Draw
