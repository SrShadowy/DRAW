#pragma once

#include "stroke_guide.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace Draw {

// F41c/F41d/F41g — o gesto da ferramenta Régua nas réguas. Modelo puro, sem Qt: muda só a guia.
// Arrastar no vazio desenha mais uma, do tipo escolhido; pegar numa a escolhe.
// Reta: as pontas giram e esticam, o corpo move. Elipse: desenhada de canto a canto; o meio e o
// contorno movem, as quatro alças esticam e giram. Curva: nasce como uma reta de três nós; puxar um
// nó a entorta e o corpo move tudo; com ela já escolhida, clicar no corpo cria um nó e clicar num
// nó de dentro o tira.

inline constexpr size_t kEllipseRimHandles = 4;
inline constexpr size_t kMaxCurveNodes = 32;

// As quatro alças do contorno, de um quarto de volta em um quarto de volta.
[[nodiscard]] std::array<Vec2, kEllipseRimHandles> EllipseRimHandles(const GuideEllipse& ellipse) noexcept;

class RulerEdit {
public:
    // A régua debaixo de `at`, a até `hit` px de canvas de uma alça ou do corpo.
    [[nodiscard]] static std::optional<size_t> RulerAt(const StrokeGuide& guide, Vec2 at, double hit);

    // `hit`: raio de acerto das alças, em px de canvas. Escolhe a régua que pegar.
    void Press(StrokeGuide& guide, Vec2 at, double hit);
    // `slack`: quanto o ponteiro anda até o clique virar arraste. `constrain` é o Shift: círculo na
    // elipse nova, ângulo de 15 em 15 graus no resto. Devolve se a guia mudou.
    bool Move(StrokeGuide& guide, Vec2 at, double slack, bool constrain);
    // Solta; um clique sem arraste cria ou tira um nó da curva. Devolve se a guia mudou.
    bool Release(StrokeGuide& guide);

private:
    enum class Part : uint8_t { None, New, StraightEnd, EllipseCenter, EllipseRim, CurveNode, Body };
    struct Hit {
        size_t ruler = 0;
        Part part = Part::None;
        size_t index = 0;   // ponta, alça ou nó
    };

    [[nodiscard]] static std::optional<Hit> HitTest(const StrokeGuide& guide, Vec2 at, double hit);
    [[nodiscard]] static std::optional<Hit> HitHandle(const GuideRuler& ruler, Vec2 at, double hit);
    void Shape(GuideRuler& ruler, Vec2 at, bool constrain) const;
    void DragPart(GuideRuler& ruler, Vec2 at, Vec2 delta, bool constrain) const;
    void DragRim(GuideEllipse& ellipse, Vec2 at, bool constrain) const noexcept;
    bool ClickCurve(GuideRuler& ruler) const;

    Hit grab_;
    GuideKind kind_ = GuideKind::Off;   // o tipo de quando apertou
    bool was_selected_ = false;         // a régua pega já era a escolhida
    Vec2 start_;
    Vec2 last_;
    bool dragging_ = false;
};

} // namespace Draw
