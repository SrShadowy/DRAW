#pragma once

#include "stroke_point.hpp"
#include <vector>
#include <functional>

namespace Draw {

// Interpolador de traço com amostragem contínua de dabs e suavização de tangentes
class StrokeInterpolator {
public:
    StrokeInterpolator() noexcept = default;
    ~StrokeInterpolator() noexcept = default;

    void Reset() noexcept;

    // Adiciona ponto estabilizado e invoca callback para cada dab carimbado ao longo do traço
    void AddPoint(const StrokePoint& pt, double spacing_ratio, double base_brush_size,
                  double min_size_ratio,
                  const std::function<void(const StrokePoint& dab)>& on_dab);

    // Finaliza o traço carimbando a cauda final se houver distância acumulada
    void Finish(const std::function<void(const StrokePoint& dab)>& on_dab);

private:
    bool has_prev_ = false;
    bool has_tangent_ = false;
    StrokePoint p_prev_;
    StrokePoint p_last_;
    Vec2 tangent_last_;
    double leftover_dist_ = 0.0;
};

} // namespace Draw