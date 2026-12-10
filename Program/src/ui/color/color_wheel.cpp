#include "color_wheel.hpp"
#include <cmath>
#include <algorithm>

namespace Draw {

ColorWheel::ColorWheel() noexcept {
    SetColor(current_color_);
}

Color32 ColorWheel::HsvToRgb(float h, float s, float v) noexcept {
    if (s <= 0.0f) {
        uint8_t c = static_cast<uint8_t>(std::clamp(v * 255.0f, 0.0f, 255.0f));
        return Color32(c, c, c, 255);
    }

    float hh = h;
    if (hh >= 360.0f) {
        hh = 0.0f;
    }
    hh /= 60.0f;
    int i = static_cast<int>(hh);
    float ff = hh - i;
    float p = v * (1.0f - s);
    float q = v * (1.0f - (s * ff));
    float t = v * (1.0f - (s * (1.0f - ff)));

    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    switch (i) {
        case 0:
            r = v;
            g = t;
            b = p;
            break;
        case 1:
            r = q;
            g = v;
            b = p;
            break;
        case 2:
            r = p;
            g = v;
            b = t;
            break;
        case 3:
            r = p;
            g = q;
            b = v;
            break;
        case 4:
            r = t;
            g = p;
            b = v;
            break;
        case 5:
        default:
            r = v;
            g = p;
            b = q;
            break;
    }

    return Color32(
        static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f)),
        static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f)),
        static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f)),
        255
    );
}

void ColorWheel::RgbToHsv(Color32 col, float& h, float& s, float& v) noexcept {
    float r = col.r / 255.0f;
    float g = col.g / 255.0f;
    float b = col.b / 255.0f;

    float min_v = std::min({r, g, b});
    float max_v = std::max({r, g, b});
    float delta = max_v - min_v;

    v = max_v;
    if (delta < 0.00001f) {
        s = 0.0f;
        h = 0.0f;
        return;
    }

    s = (max_v > 0.0f) ? (delta / max_v) : 0.0f;

    if (r >= max_v) {
        h = (g - b) / delta;
    } else if (g >= max_v) {
        h = 2.0f + (b - r) / delta;
    } else {
        h = 4.0f + (r - g) / delta;
    }

    h *= 60.0f;
    if (h < 0.0f) {
        h += 360.0f;
    }
}

void ColorWheel::SetColor(Color32 col) noexcept {
    current_color_ = col;
    RgbToHsv(col, hue_, sat_, val_);
}

bool ColorWheel::RenderImGui(float size) {
    // Interface agnóstica para renderização em Dear ImGui
    // Calcula as cores para exibição na paleta
    current_color_ = HsvToRgb(hue_, sat_, val_);
    return false;
}

} // namespace Draw
