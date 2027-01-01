#pragma once

#include "../../core/base/types.hpp"
#include <QImage>

namespace Draw {

// F28 — filtro so da apresentacao (nao escreve no documento). Reaproveita a matematica BT.601
// do "Cor da Camada" das camadas de rascunho: preto + branco = luminancia.
[[nodiscard]] Color32 DesaturateColor(Color32 color) noexcept;
[[nodiscard]] QImage DesaturateImage(const QImage& source);

// F69 — luz e sombra em poucos tons: cada cor vira o cinza da faixa dela.
inline constexpr int kViewTones = 4;
[[nodiscard]] Color32 ToneColor(Color32 color) noexcept;
[[nodiscard]] QImage ToneImage(const QImage& source);

} // namespace Draw
