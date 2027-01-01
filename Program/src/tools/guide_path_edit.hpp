#pragma once

#include "stroke_guide.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace Draw {

// F41d — o gesto da ferramenta Régua na elipse e na curva. Modelo puro, sem Qt: muda só a guia.
// Elipse: arrastar no vazio desenha de canto a canto; o meio e o contorno movem; as quatro alças
// esticam e giram. Curva: arrastar no vazio desenha uma reta de três nós; puxar um nó a entorta; o
// corpo move tudo; clicar no corpo cria um nó e clicar num nó de dentro o tira.

inline constexpr size_t kEllipseRimHandles = 4;
inline constexpr size_t kMaxCurveNodes = 32;

// As quatro alças do contorno, de um quarto de volta em um quarto de volta.
[[nodiscard]] std::array<Vec2, kEllipseRimHandles> EllipseRimHandles(const GuideEllipse& ellipse) noexcept;

class GuidePathEdit {
public:
    // `hit`: raio de acerto das alças, em px de canvas.
    void Press(const StrokeGuide& guide, Vec2 at, double hit);
    // `slack`: quanto o ponteiro anda até o clique virar arraste. `constrain` é o Shift: círculo na
    // elipse nova, ângulo de 15 em 15 graus no resto. Devolve se a guia mudou.
    bool Move(StrokeGuide& guide, Vec2 at, double slack, bool constrain);
    // Solta; um clique sem arraste cria ou tira um nó da curva. Devolve se a guia mudou.
    bool Release(StrokeGuide& guide);

private:
    enum class Grab : uint8_t { None, New, EllipseCenter, EllipseRim, CurveNode, Body };

    void DrawNew(StrokeGuide& guide, Vec2 at, bool constrain) const;
    void DragRim(GuideEllipse& ellipse, Vec2 at, bool constrain) const noexcept;
    bool ClickCurve(StrokeGuide& guide) const;

    Grab grab_ = Grab::None;
    GuideKind kind_ = GuideKind::Off;   // o tipo de quando apertou
    size_t index_ = 0;                  // alça ou nó
    Vec2 start_;
    Vec2 last_;
    bool dragging_ = false;
};

} // namespace Draw
