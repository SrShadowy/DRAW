#pragma once

#include <cstdint>
#include <cstddef>
#include <cmath>
#include <algorithm>
#include <numbers>

namespace Draw {

// Constantes matemáticas fundamentais
inline constexpr double kPi = std::numbers::pi;
inline constexpr double kDegToRad = std::numbers::pi / 180.0;
inline constexpr double kRadToDeg = 180.0 / std::numbers::pi;

constexpr double DegToRad(double deg) noexcept {
    return deg * kDegToRad;
}

constexpr double RadToDeg(double rad) noexcept {
    return rad * kRadToDeg;
}

// Status codes para operações do sistema (Cleanroom Error Handling)
enum class Status : int32_t {
    Success = 0,
    ErrorGeneric = -1,
    OutOfMemory = -2,
    InvalidParam = -3,
    FileNotFound = -4,
    CorruptedData = -5,
    NotImplemented = -6,
    UnsupportedVersion = -7,
    IOError = -8
};

inline bool IsOk(Status s) noexcept {
    return s == Status::Success;
}

// Formato de cor RGBA 32-bit nativo (1 byte por canal)
struct Color32 {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;

    constexpr Color32() noexcept = default;
    constexpr Color32(uint8_t r_, uint8_t g_, uint8_t b_, uint8_t a_ = 255) noexcept
        : r(r_), g(g_), b(b_), a(a_) {}

    static constexpr Color32 Transparent() noexcept {
        return Color32(0, 0, 0, 0);
    }
    static constexpr Color32 White() noexcept {
        return Color32(255, 255, 255, 255);
    }
    static constexpr Color32 Black() noexcept {
        return Color32(0, 0, 0, 255);
    }

    constexpr bool operator==(const Color32& o) const noexcept {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }
    constexpr bool operator!=(const Color32& o) const noexcept {
        return !(*this == o);
    }
};

// Coordenadas e vetores 2D em ponto flutuante de alta precisão
struct Vec2 {
    double x = 0.0;
    double y = 0.0;

    constexpr Vec2() noexcept = default;
    constexpr Vec2(double x_, double y_) noexcept : x(x_), y(y_) {}

    constexpr Vec2 operator+(const Vec2& o) const noexcept { return Vec2(x + o.x, y + o.y); }
    constexpr Vec2 operator-(const Vec2& o) const noexcept { return Vec2(x - o.x, y - o.y); }
    constexpr Vec2 operator*(double s) const noexcept { return Vec2(x * s, y * s); }
    constexpr friend Vec2 operator*(double s, const Vec2& v) noexcept { return Vec2(v.x * s, v.y * s); }
    constexpr Vec2 operator/(double s) const noexcept { return Vec2(x / s, y / s); }

    double LengthSquared() const noexcept { return x * x + y * y; }
    double Length() const noexcept { return std::sqrt(LengthSquared()); }
};

// Retângulo delimitador para otimização de regiões sujas e seleções
struct RectI {
    int32_t x0 = 0;
    int32_t y0 = 0;
    int32_t x1 = 0;
    int32_t y1 = 0;

    constexpr RectI() noexcept = default;
    constexpr RectI(int32_t x0_, int32_t y0_, int32_t x1_, int32_t y1_) noexcept
        : x0(x0_), y0(y0_), x1(x1_), y1(y1_) {}

    int32_t Width() const noexcept { return x1 - x0; }
    int32_t Height() const noexcept { return y1 - y0; }
    bool IsEmpty() const noexcept { return x1 <= x0 || y1 <= y0; }

    constexpr bool Contains(int32_t x, int32_t y) const noexcept {
        return x >= x0 && x < x1 && y >= y0 && y < y1;
    }

    static inline RectI FromPoints(Vec2 p0, Vec2 p1) noexcept {
        int32_t rx0 = static_cast<int32_t>(std::floor(std::min(p0.x, p1.x)));
        int32_t ry0 = static_cast<int32_t>(std::floor(std::min(p0.y, p1.y)));
        int32_t rx1 = static_cast<int32_t>(std::ceil(std::max(p0.x, p1.x)));
        int32_t ry1 = static_cast<int32_t>(std::ceil(std::max(p0.y, p1.y)));
        return RectI(rx0, ry0, rx1, ry1);
    }

    void ExpandToInclude(int32_t x, int32_t y) noexcept {
        if (IsEmpty()) {
            x0 = x;
            y0 = y;
            x1 = x + 1;
            y1 = y + 1;
            return;
        }
        if (x < x0) {
            x0 = x;
        }
        if (x >= x1) {
            x1 = x + 1;
        }
        if (y < y0) {
            y0 = y;
        }
        if (y >= y1) {
            y1 = y + 1;
        }
    }

    [[nodiscard]] constexpr RectI Expanded(int32_t margin) const noexcept {
        return RectI(x0 - margin, y0 - margin, x1 + margin, y1 + margin);
    }

    [[nodiscard]] constexpr RectI ClampedTo(int32_t min_x, int32_t min_y, int32_t max_x, int32_t max_y) const noexcept {
        return RectI(std::clamp(x0, min_x, max_x),
                     std::clamp(y0, min_y, max_y),
                     std::clamp(x1, min_x, max_x),
                     std::clamp(y1, min_y, max_y));
    }

    [[nodiscard]] constexpr RectI Intersected(const RectI& o) const noexcept {
        int32_t ix0 = std::max(x0, o.x0);
        int32_t iy0 = std::max(y0, o.y0);
        int32_t ix1 = std::min(x1, o.x1);
        int32_t iy1 = std::min(y1, o.y1);
        if (ix1 <= ix0 || iy1 <= iy0) {
            return RectI();
        }
        return RectI(ix0, iy0, ix1, iy1);
    }
};

} // namespace Draw
