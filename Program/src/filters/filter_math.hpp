#pragma once

#include "../core/base/types.hpp"
#include <array>
#include <vector>
#include <cstdint>

namespace Draw {

class FilterMath {
public:
    // Constrói tabela LUT [0..255] para Brilho (-100 a +100) e Contraste (-100 a +100)
    static void BuildBrightnessContrastLut(int brightness, int contrast,
                                          std::array<uint8_t, 256>& out_lut) noexcept;

    // Aplica a tabela LUT preservando o canal alfa
    [[nodiscard]] static inline Color32 ApplyLut(Color32 in, const std::array<uint8_t, 256>& lut) noexcept {
        if (in.a == 0) {
            return Color32::Transparent();
        }
        return Color32(lut[in.r], lut[in.g], lut[in.b], in.a);
    }

    // Conversões de Espaço de Cor RGB <-> HSV
    // h: [0.0, 360.0), s: [0.0, 1.0], v: [0.0, 1.0]
    static void RgbToHsv(Color32 in, float& h, float& s, float& v) noexcept;
    static Color32 HsvToRgb(float h, float s, float v, uint8_t a = 255) noexcept;

    // Aplicação direta de ajuste HSV
    // hue_deg: [-180, +180], sat_percent: [-100, +100], val_percent: [-100, +100]
    [[nodiscard]] static Color32 ApplyHsvAdjustment(Color32 in, int hue_deg,
                                                    int sat_percent, int val_percent) noexcept;

    // Calcula os pesos 1D normalizados para o kernel gaussiano
    static void ComputeGaussianKernel(float radius, std::vector<float>& out_weights) noexcept;

    // Desfoque Gaussiano 2D Separável com premultiplicação de alfa temporária
    // (impede surgimento de bordas/halos escuros ao redor de regiões transparentes)
    static void SeparableGaussianBlur(const Color32* src, Color32* dst,
                                     int32_t width, int32_t height, float radius);
};

} // namespace Draw
