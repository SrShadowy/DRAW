#pragma once

#include "linework_model.hpp"
#include <vector>

namespace Draw {

// Distância máxima entre amostras consecutivas da curva (em pixels de canvas, sobre a corda).
inline constexpr double kLineworkSampleSpacingPx = 1;

// Ponto amostrado da curva já com espessura e cor interpoladas.
struct LineworkSample {
    Vec2 position{0, 0};
    float radius = 0;     // meia espessura em pixels, sem piso (pressão 0 dá raio 0)
    Color32 color = Color32::Black();
};

// Catmull-Rom uniforme entre p1 e p2 (t em [0, 1]); passa exatamente por p1 (t=0) e p2 (t=1).
[[nodiscard]] Vec2 CatmullRomPoint(const Vec2& p0, const Vec2& p1, const Vec2& p2, const Vec2& p3, double t) noexcept;

// Quantidade de segmentos da curva: 0 para < 2 nós, n-1 para aberto, n para fechado (>= 3 nós).
[[nodiscard]] size_t SegmentCount(const LineworkStroke& stroke) noexcept;

// Amostras de UM segmento (as intermediárias + o nó final), sem a amostra inicial.
// A concatenação de todos os segmentos, precedida da amostra do primeiro nó, é SampleStroke.
[[nodiscard]] std::vector<LineworkSample> SampleSegment(const LineworkStroke& stroke, size_t segment);

// A curva em `param` (parte inteira = segmento, fração = quanto se andou nele). O fechado dá a volta; o
// aberto para nas pontas.
[[nodiscard]] LineworkSample SampleAt(const LineworkStroke& stroke, double param);

// Derivada da curva no segmento, em `t` de 0 a 1.
[[nodiscard]] Vec2 TangentAt(const LineworkStroke& stroke, size_t segment, double t);

// Amostra o traço inteiro em ordem. Determinístico: a saída depende só dos nós e de is_closed.
// - 0 nós: vazio. 1 nó: uma amostra (ponto). Fechado exige >= 3 nós (senão é tratado como aberto).
// - Cada nó aparece exatamente como uma amostra (fronteira de segmento).
[[nodiscard]] std::vector<LineworkSample> SampleStroke(const LineworkStroke& stroke);

// As mesmas amostras de SampleStroke, só nos trechos que podem tocar `area`: cada item é um trecho
// contínuo. O resto é pulado sem ser calculado, então um traço que sai muito da folha não custa mais.
[[nodiscard]] std::vector<std::vector<LineworkSample>> SampleStrokeNear(const LineworkStroke& stroke,
                                                                        const RectI& area);

// Retângulo de pixels tocados pelas amostras do traço (curva + meia espessura + borda AA). Sai dos
// extremos da curva, sem amostrá-la.
[[nodiscard]] RectI StrokeBounds(const LineworkStroke& stroke);

// Retângulo de pixels tocados por UM segmento, incluindo a amostra do nó inicial.
// Usado para calcular a área suja de uma edição sem recorrer aos bounds do traço inteiro.
// `segment` pode ser negativo (vizinhanca de um no editado): e enrolado ou limitado ao intervalo.
[[nodiscard]] RectI SegmentBounds(const LineworkStroke& stroke, long segment);

} // namespace Draw
