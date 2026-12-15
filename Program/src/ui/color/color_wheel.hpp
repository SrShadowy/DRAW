#pragma once

#include "../../core/base/types.hpp"

namespace Draw {

// Círculo de cores clássico do SAI (Anel externo de Hue + Quadrado interno de Saturação/Valor)
class ColorWheel {
public:
    ColorWheel() noexcept;
    ~ColorWheel() noexcept = default;

    // Converte HSV para RGB
    static Color32 HsvToRgb(float h, float s, float v) noexcept;

    // Converte RGB para HSV
    static void RgbToHsv(Color32 col, float& h, float& s, float& v) noexcept;

    // Atualiza cor ativa
    void SetColor(Color32 col) noexcept;
    [[nodiscard]] Color32 CurrentColor() const noexcept { return current_color_; }

    [[nodiscard]] float Hue() const noexcept { return hue_; }
    [[nodiscard]] float Saturation() const noexcept { return sat_; }
    [[nodiscard]] float Value() const noexcept { return val_; }

    // Renderiza o widget com Dear ImGui
    bool RenderImGui(float size = 180.0f);

private:
    float hue_ = 0.0f;       // [0, 360)
    float sat_ = 1.0f;       // [0, 1]
    float val_ = 1.0f;       // [0, 1]
    Color32 current_color_{255, 0, 0, 255};
};

} // namespace Draw
