#pragma once

#include <cmath>

// Sliders em % das Configurações do Pincel (F17–F19): fração <-> inteiro do slider.
namespace Draw::BrushSettingsPercent {

inline constexpr int kPercentScale = 100;

inline int ToPercent(double fraction) {
    return static_cast<int>(std::lround(fraction * kPercentScale));
}

inline double FromPercent(int percent) {
    return static_cast<double>(percent) / kPercentScale;
}

} // namespace Draw::BrushSettingsPercent
