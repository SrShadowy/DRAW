#pragma once

#include "raster_image_codec.hpp"
#include <cstdint>

namespace Draw {

// Redimensiona uma imagem RGBA de alfa reto (F42f). Cúbica (Catmull-Rom); ao reduzir, a janela cresce na
// mesma proporção, então cada pixel novo é a média do trecho que ele cobre. A conta é pré-multiplicada:
// a cor de um pixel transparente não vaza para a borda. Mesmo tamanho = mesmos bytes.
[[nodiscard]] RasterImageBuffer ScaleRgba(const RasterImageBuffer& image, int32_t width, int32_t height);

} // namespace Draw
