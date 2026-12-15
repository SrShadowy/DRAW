#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/layers/layer.hpp"
#include "filter_math.hpp"
#include <unordered_map>
#include <vector>
#include <cstdint>

namespace Draw {

class FilterRunner {
public:
    // Captura os ladrilhos base da camada (relevantes para a seleção atual ou para os limites da camada)
    static void CaptureLayerTiles(const Canvas& canvas, const Layer& layer,
                                  std::unordered_map<uint64_t, TilePtr>& out_base_tiles,
                                  float expand_margin = 0.0f);

    // Restaura o estado anterior dos ladrilhos a partir do mapa base
    static void RestoreTiles(Layer& layer,
                             const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                             std::vector<std::pair<int32_t, int32_t>>& out_dirty);

    // Aplica o filtro de Brilho e Contraste
    static void ApplyBrightnessContrast(Canvas& canvas, Layer& layer,
                                        int brightness, int contrast,
                                        const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                                        std::vector<std::pair<int32_t, int32_t>>& out_dirty);

    // Aplica o filtro de Matiz / Saturação / Luminosidade (HSV)
    static void ApplyHueSaturation(Canvas& canvas, Layer& layer,
                                  int hue_deg, int sat_percent, int val_percent,
                                  const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                                  std::vector<std::pair<int32_t, int32_t>>& out_dirty);

    // Computa o Desfoque Gaussiano de forma desacoplada (thread-safe, sem mutar a Layer diretamente)
    static void ComputeGaussianBlur(const Canvas& canvas, const Layer& layer,
                                   float radius,
                                   const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                                   std::unordered_map<uint64_t, TilePtr>& out_computed_tiles,
                                   std::vector<std::pair<int32_t, int32_t>>& out_dirty);

    // Aplica o filtro de Desfoque Gaussiano
    static void ApplyGaussianBlur(Canvas& canvas, Layer& layer,
                                 float radius,
                                 const std::unordered_map<uint64_t, TilePtr>& base_tiles,
                                 std::vector<std::pair<int32_t, int32_t>>& out_dirty);
};

} // namespace Draw
