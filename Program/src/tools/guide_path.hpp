#pragma once

#include "../core/base/types.hpp"
#include <cstddef>
#include <span>
#include <vector>

namespace Draw {

// F41d — caminho de uma régua que não é reta (elipse ou curva): uma linha quebrada bem fina, com o
// comprimento medido ao longo dela. O traço anda por esse comprimento, nunca em linha reta entre
// dois lugares do caminho, então não corta a curva por dentro. Modelo puro, sem Qt.

// Raio mínimo da elipse, em px de canvas.
inline constexpr double kMinEllipseRadiusPx = 2.0;
// Distância entre os pontos que o traço recebe ao andar pelo caminho, em px de canvas.
inline constexpr double kGuidePathStepPx = 3.0;

struct GuideEllipse {
    Vec2 center;
    double radius_x = 0;
    double radius_y = 0;
    double angle_rad = 0;

    // Ponto da elipse no parâmetro `t` (radianos, antes do giro).
    [[nodiscard]] Vec2 At(double t) const noexcept;
};

class GuidePath {
public:
    [[nodiscard]] static GuidePath OfEllipse(const GuideEllipse& ellipse);
    // Curva suave que passa por todos os nós (pelo menos dois).
    [[nodiscard]] static GuidePath OfCurve(std::span<const Vec2> nodes);

    [[nodiscard]] bool Empty() const noexcept { return points_.size() < 2; }
    [[nodiscard]] double Length() const noexcept { return Empty() ? 0 : along_.back(); }
    [[nodiscard]] const std::vector<Vec2>& Points() const noexcept { return points_; }

    // Lugar do caminho a `along` px do começo. No fechado a conta dá a volta; no aberto para na ponta.
    [[nodiscard]] Vec2 At(double along) const noexcept;
    // O lugar mais próximo de `p` no caminho inteiro.
    [[nodiscard]] double Nearest(Vec2 p) const noexcept;
    // Para onde vai quem estava em `from` e agora tem o ponteiro em `p`. Só alcança o que está
    // perto de `from` ao longo do caminho: passar ao lado de outro trecho não faz o traço pular
    // para ele. No fechado o valor continua contando depois de cada volta.
    [[nodiscard]] double Follow(double from, Vec2 p) const noexcept;
    // Em que trecho entre nós da curva cai `along` (0 = entre o primeiro e o segundo nó).
    [[nodiscard]] size_t CurveSpanAt(double along) const noexcept;

private:
    struct Place {
        double along = 0;
        double distance = 0;
    };

    void Measure();
    [[nodiscard]] Place NearestBetween(double low, double high, Vec2 p) const noexcept;

    std::vector<Vec2> points_;
    std::vector<double> along_;          // comprimento até cada ponto
    std::vector<size_t> node_points_;    // em `points_`, onde está cada nó da curva
    bool closed_ = false;
};

} // namespace Draw
