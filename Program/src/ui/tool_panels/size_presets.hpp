#pragma once

#include <array>

namespace Draw {

// Os tamanhos prontos do pincel, em pixels: a grade do Estabilizador e o "…" das bolinhas do Básico.
inline constexpr std::array<double, 15> kSizePresetsPx{1, 2, 3, 5, 8, 12, 20, 35, 50, 80, 150, 300, 600, 1500, 5000};

} // namespace Draw
