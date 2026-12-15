#pragma once

#include "../core/base/types.hpp"

namespace Draw {

// Pacote de coordenadas de caneta normalizado de alta precisão
struct StrokePoint {
    Vec2 pos{0.0, 0.0};
    double pressure = 1.0;  // Normalizado [0.0, 1.0]
    double tilt = 0.0;      // Inclinação [0, pi]
    double azimuth = 0.0;   // Ângulo de rotação [-pi, pi]
    double timestamp = 0.0; // Milissegundos

    constexpr StrokePoint() noexcept = default;
    constexpr StrokePoint(Vec2 pos_, double pressure_, double tilt_ = 0.0, 
                          double azimuth_ = 0.0, double timestamp_ = 0.0) noexcept
        : pos(pos_), pressure(pressure_), tilt(tilt_), azimuth(azimuth_), timestamp(timestamp_) {}

    // Interpolação linear entre dois pontos de traço
    static constexpr StrokePoint Lerp(const StrokePoint& a, const StrokePoint& b, double t) noexcept {
        return StrokePoint(
            a.pos + (b.pos - a.pos) * t,
            a.pressure + (b.pressure - a.pressure) * t,
            a.tilt + (b.tilt - a.tilt) * t,
            a.azimuth + (b.azimuth - a.azimuth) * t,
            a.timestamp + (b.timestamp - a.timestamp) * t
        );
    }
};

} // namespace Draw
