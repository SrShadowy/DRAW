#include "color_jitter.hpp"

#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr double kMaxChannel = 255;
constexpr double kFullTurn = 360;
constexpr double kSextant = 60;

struct Hsv {
    double h = 0;   // [0, 360)
    double s = 0;   // [0, 1]
    double v = 0;   // [0, 1]
};

Hsv ToHsv(Color32 c) {
    const double r = c.r / kMaxChannel;
    const double g = c.g / kMaxChannel;
    const double b = c.b / kMaxChannel;
    const double hi = std::max({r, g, b});
    const double lo = std::min({r, g, b});
    const double d = hi - lo;
    Hsv out;
    out.v = hi;
    out.s = hi > 0 ? d / hi : 0;
    if (d > 0) {
        if (hi == r) {
            out.h = kSextant * std::fmod((g - b) / d, 6);
        } else if (hi == g) {
            out.h = kSextant * ((b - r) / d + 2);
        } else {
            out.h = kSextant * ((r - g) / d + 4);
        }
        if (out.h < 0) {
            out.h += kFullTurn;
        }
    }
    return out;
}

Color32 FromHsv(const Hsv& c, uint8_t alpha) {
    const double chroma = c.v * c.s;
    const double hp = c.h / kSextant;
    const double x = chroma * (1 - std::abs(std::fmod(hp, 2) - 1));
    double r = 0;
    double g = 0;
    double b = 0;
    switch (static_cast<int>(hp) % 6) {
        case 0: r = chroma; g = x; break;
        case 1: r = x; g = chroma; break;
        case 2: g = chroma; b = x; break;
        case 3: g = x; b = chroma; break;
        case 4: r = x; b = chroma; break;
        default: r = chroma; b = x; break;
    }
    const double m = c.v - chroma;
    const auto byte = [m](double ch) {
        return static_cast<uint8_t>(std::lround(std::clamp<double>((ch + m) * kMaxChannel, 0, kMaxChannel)));
    };
    return Color32(byte(r), byte(g), byte(b), alpha);
}

} // namespace

Color32 JitterColor(Color32 base, double hue_deg, double saturation, double value) noexcept {
    if (hue_deg == 0 && saturation == 0 && value == 0) {
        return base;
    }
    Hsv c = ToHsv(base);
    c.h = std::fmod(c.h + hue_deg, kFullTurn);
    if (c.h < 0) {
        c.h += kFullTurn;
    }
    c.s = std::clamp<double>(c.s + saturation, 0, 1);
    c.v = std::clamp<double>(c.v + value, 0, 1);
    return FromHsv(c, base.a);
}

} // namespace Draw
