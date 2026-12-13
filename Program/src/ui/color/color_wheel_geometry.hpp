#pragma once

#include "../../io/user_settings_color_io.hpp"
#include <QPointF>
#include <QRectF>
#include <QSizeF>

// F43 — geometria dos formatos do seletor de cor. Só contas: onde cada parte fica no widget e a
// ida e volta entre posição e cor (matiz em graus, saturação e valor de 0 a 1). Sem estado e sem
// pintura, para o widget e os testes usarem as mesmas contas.
namespace Draw::ColorWheelGeometry {

// Cabeçalho do widget (amostras de cor e caixa hexadecimal) e folgas em volta do formato.
inline constexpr double kHeaderHeightPx = 36;
inline constexpr double kBottomMarginPx = 8;
inline constexpr double kSideMarginsPx = 16;
inline constexpr double kMinWheelSidePx = 60;
inline constexpr double kWheelInsetPx = 4;
// Anel de matiz e o quadrado dentro dele (lado = raio interno × fator: cabe sem tocar o anel).
inline constexpr double kHueRingWidthPx = 18;
inline constexpr double kSvSquareFactor = 1.24;
// Triângulo: folga entre os vértices e o anel; ângulos dos vértices (anti-horário, 0 = direita).
inline constexpr double kTriangleGapPx = 4;
inline constexpr double kTriangleHueVertexDeg = 0;
inline constexpr double kTriangleWhiteVertexDeg = 120;
inline constexpr double kTriangleBlackVertexDeg = 240;
// Barra lateral: matiz no formato Quadrado, valor na esfera cromática.
inline constexpr double kSideBarWidthPx = 14;
inline constexpr double kSideBarGapPx = 8;
inline constexpr double kFullTurnDeg = 360;

struct Hsv {
    double hue_deg = 0;
    double sat = 0;
    double val = 0;
};

struct Triangle {
    QPointF hue;     // matiz pura
    QPointF white;
    QPointF black;
};

// Onde cada parte fica. Só os campos do formato pedido são preenchidos; os outros ficam vazios.
struct Layout {
    QRectF wheel;             // quadrado em que o formato cabe, abaixo do cabeçalho
    QPointF center;
    double ring_outer = 0;    // anel de matiz (RingSquare, Triangle)
    double ring_inner = 0;
    QRectF sv_rect;           // saturação × valor (RingSquare, Square)
    Triangle triangle;        // Triangle
    QPointF disc_center;      // Disc
    double disc_radius = 0;
    QRectF side_bar;          // Square (matiz) e Disc (valor)
};

[[nodiscard]] Layout ComputeLayout(QSizeF widget_size, ColorWheelShape shape) noexcept;

// O formato tem anel de matiz / barra lateral?
[[nodiscard]] bool HasHueRing(ColorWheelShape shape) noexcept;
[[nodiscard]] bool HasSideBar(ColorWheelShape shape) noexcept;

// Triângulo: pesos dos vértices são matiz = s·v, branco = v·(1 − s), preto = 1 − v.
[[nodiscard]] QPointF TrianglePoint(const Triangle& triangle, double sat, double val) noexcept;
// O ponto do triângulo mais perto de `point` (o próprio, se já estiver dentro).
[[nodiscard]] QPointF ClampToTriangle(const Triangle& triangle, QPointF point) noexcept;
// Saturação e valor de um ponto (trazido para dentro do triângulo). No vértice preto a saturação
// não existe: fica `fallback_sat`.
void TriangleSatVal(const Triangle& triangle, QPointF point, double fallback_sat,
                    double& out_sat, double& out_val) noexcept;

// Esfera cromática: matiz no ângulo, saturação no raio.
[[nodiscard]] QPointF DiscPoint(QPointF center, double radius, double hue_deg, double sat) noexcept;
// No centro a matiz não existe: fica `fallback_hue_deg`. Fora do disco a saturação é 1.
void DiscHueSat(QPointF center, double radius, QPointF point, double fallback_hue_deg,
                double& out_hue_deg, double& out_sat) noexcept;

// Ângulo (matiz) de um ponto em volta do centro, em [0, 360), anti-horário a partir da direita.
[[nodiscard]] double AngleDeg(QPointF center, QPointF point) noexcept;
// Posição ao longo da barra: 0 no topo, 1 embaixo.
[[nodiscard]] double BarFraction(const QRectF& bar, QPointF point) noexcept;
// Matiz de uma fração da barra, sempre abaixo de 360.
[[nodiscard]] double HueFromFraction(double fraction) noexcept;

// Onde a cor está no formato: a marca principal (quadrado, triângulo ou disco) e a secundária
// (anel de matiz ou barra lateral).
[[nodiscard]] QPointF MainIndicator(const Layout& layout, ColorWheelShape shape, const Hsv& color) noexcept;
[[nodiscard]] QPointF SecondaryIndicator(const Layout& layout, ColorWheelShape shape, const Hsv& color) noexcept;

} // namespace Draw::ColorWheelGeometry
