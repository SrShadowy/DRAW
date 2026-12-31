#pragma once

// Onde passa uma linha de 1 px para sair nítida: no meio dos pixels da beirada, não entre eles.

#include <QRectF>

namespace Draw {

inline constexpr double kHalfPixel = 0.5;

[[nodiscard]] inline QRectF BorderRect(const QRectF& area) {
    return area.adjusted(kHalfPixel, kHalfPixel, -kHalfPixel, -kHalfPixel);
}

} // namespace Draw
