#pragma once

#include "../core/base/types.hpp"
#include <cstdint>
#include <vector>

namespace Draw {

// F54 — formas desenhadas arrastando. Geometria pura: o contorno vira pontos para o motor de pincel
// (I8), com o mesmo passo e os mesmos auxiliares da forma automática (F26).

// O valor numérico aparece no painel (dado do combo); só acrescentar no fim.
enum class ShapeKind : uint8_t { Line = 0, Rectangle, Ellipse };

enum class ShapePaint : uint8_t {
    Outline = 0,   // o contorno, com o pincel
    Fill,          // só o preenchimento, na cor principal
    Both           // preenchimento na cor secundária e o contorno por cima
};

struct ShapeSettings {
    ShapeKind kind = ShapeKind::Rectangle;
    ShapePaint paint = ShapePaint::Outline;
    bool from_center = false;   // o arraste começa no centro da forma, não no canto

    [[nodiscard]] bool Fills() const noexcept { return kind != ShapeKind::Line && paint != ShapePaint::Outline; }
    [[nodiscard]] bool Strokes() const noexcept { return kind == ShapeKind::Line || paint != ShapePaint::Fill; }
    bool operator==(const ShapeSettings&) const = default;
};

// Passo do ângulo da linha com a proporção presa, em graus.
inline constexpr double kShapeLineAngleStepDeg = 15.0;

// As pontas da forma: as da linha, ou cantos opostos da caixa.
struct ShapeEnds {
    Vec2 a;
    Vec2 b;
};

// Do arraste `start` → `cursor` às pontas. `keep_proportion`: quadrado, círculo, ou linha em múltiplos
// de kShapeLineAngleStepDeg.
[[nodiscard]] ShapeEnds ShapeEndsFromDrag(const ShapeSettings& settings, Vec2 start, Vec2 cursor,
                                          bool keep_proportion) noexcept;

// O contorno como caminho para o motor. Retângulo e elipse terminam no ponto inicial, `a` (na elipse,
// o ponto mais perto da direção de `a`).
[[nodiscard]] std::vector<Vec2> ShapePath(ShapeKind kind, const ShapeEnds& ends);

} // namespace Draw
