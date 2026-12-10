#include "color_mix.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr float kByteMax = 255.0f;

// Curva de transferência sRGB (IEC 61966-2-1).
constexpr float kSrgbKnee = 0.04045f;
constexpr float kLinearKnee = 0.0031308f;
constexpr float kSrgbSlope = 12.92f;
constexpr float kSrgbOffset = 0.055f;
constexpr float kSrgbGamma = 2.4f;

using Matrix3 = std::array<std::array<float, 3>, 3>;

// OKLab (Björn Ottosson): RGB linear -> cones LMS e volta.
constexpr Matrix3 kRgbToLms = {{{0.4122214708f, 0.5363325363f, 0.0514459929f},
                                {0.2119034982f, 0.6806995451f, 0.1073969566f},
                                {0.0883024619f, 0.2817188376f, 0.6299787005f}}};
constexpr Matrix3 kLmsToRgb = {{{4.0767416621f, -3.3077115913f, 0.2309699292f},
                                {-1.2684380046f, 2.6097574011f, -0.3413193965f},
                                {-0.0041960863f, -0.7034186147f, 1.7076147010f}}};

// Peso de (R, G, B) linear em cada faixa; cada linha soma 1, então branco e cinzas ficam planos.
// Valores ajustados por busca numérica para misturas de referência de tinta (azul+amarelo = verde,
// vermelho+amarelo = laranja, vermelho+azul = roxo, preto+branco = cinza médio-escuro).
constexpr std::array<std::array<float, 3>, kMixBands> kBandWeights = {{{0.681f, 0.318f, 0.001f},
                                                                       {0.014f, 0.807f, 0.179f},
                                                                       {0.001f, 0.001f, 0.998f},
                                                                       {0.331f, 0.668f, 0.001f},
                                                                       {0.001f, 0.000f, 0.999f},
                                                                       {0.007f, 0.800f, 0.193f}}};
// Reflectância mínima de uma tinta: sem ela um canal zero dominaria qualquer mistura.
constexpr float kReflectanceFloor = 0.024f;

float ToLinear(uint8_t value) noexcept {
    static const auto table = []() {
        std::array<float, 256> t{};
        for (size_t i = 0; i < t.size(); ++i) {
            const float c = static_cast<float>(i) / kByteMax;
            t[i] = (c <= kSrgbKnee) ? c / kSrgbSlope
                                    : std::pow((c + kSrgbOffset) / (1.0f + kSrgbOffset), kSrgbGamma);
        }
        return t;
    }();
    return table[value];
}

// Função tabelada em [lo, hi] com interpolação linear: pow/log/exp por pixel custavam a maior parte
// do traço. 16384 passos deixam o erro muito abaixo de 1/100 de nível de 8 bits.
class Table {
public:
    template <typename Fn>
    Table(float lo, float hi, Fn fn) : lo_(lo), scale_(kSteps / (hi - lo)) {
        for (int i = 0; i <= kSteps; ++i) {
            values_[i] = fn(lo + static_cast<float>(i) / scale_);
        }
        values_[kSteps + 1] = values_[kSteps];
    }

    [[nodiscard]] float operator()(float x) const noexcept {
        const float pos = std::clamp((x - lo_) * scale_, 0.0f, static_cast<float>(kSteps));
        const int i = static_cast<int>(pos);
        return values_[i] + (values_[i + 1] - values_[i]) * (pos - static_cast<float>(i));
    }

private:
    static constexpr int kSteps = 2048;
    std::array<float, kSteps + 2> values_{};
    float lo_;
    float scale_;
};

double ToSrgbByte(float linear) noexcept {
    static const Table table(0.0f, 1.0f, [](float c) {
        return kByteMax * ((c <= kLinearKnee)
            ? c * kSrgbSlope
            : (1.0f + kSrgbOffset) * std::pow(c, 1.0f / kSrgbGamma) - kSrgbOffset);
    });
    return static_cast<double>(table(linear));
}

const Table& LogReflectance() noexcept {
    static const Table table(kReflectanceFloor, 1.0f, [](float r) { return std::log(r); });
    return table;
}

const Table& ExpReflectance() noexcept {
    static const Table table(std::log(kReflectanceFloor), 0.0f, [](float v) {
        return (std::exp(v) - kReflectanceFloor) / (1.0f - kReflectanceFloor);
    });
    return table;
}

std::array<float, 3> Multiply(const Matrix3& m, const std::array<float, 3>& v) noexcept {
    std::array<float, 3> out{};
    for (size_t row = 0; row < 3; ++row) {
        out[row] = m[row][0] * v[0] + m[row][1] * v[1] + m[row][2] * v[2];
    }
    return out;
}

// Volta das faixas para RGB: pseudo-inversa (WᵀW)⁻¹Wᵀ de kBandWeights, calculada uma vez.
using BandsToRgb = std::array<std::array<float, kMixBands>, 3>;

const BandsToRgb& PseudoInverse() noexcept {
    static const BandsToRgb inverse = []() {
        double n[3][3] = {};
        for (const auto& w : kBandWeights) {
            for (int i = 0; i < 3; ++i) {
                for (int j = 0; j < 3; ++j) {
                    n[i][j] += static_cast<double>(w[i]) * w[j];
                }
            }
        }
        double adj[3][3];
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                adj[j][i] = n[(i + 1) % 3][(j + 1) % 3] * n[(i + 2) % 3][(j + 2) % 3] -
                            n[(i + 1) % 3][(j + 2) % 3] * n[(i + 2) % 3][(j + 1) % 3];
            }
        }
        const double det = n[0][0] * adj[0][0] + n[0][1] * adj[1][0] + n[0][2] * adj[2][0];
        BandsToRgb out{};
        for (int c = 0; c < 3; ++c) {
            for (int band = 0; band < kMixBands; ++band) {
                double sum = 0.0;
                for (int k = 0; k < 3; ++k) {
                    sum += adj[c][k] * kBandWeights[band][k];
                }
                out[c][band] = static_cast<float>(sum / det);
            }
        }
        return out;
    }();
    return inverse;
}

} // namespace

MixVector EncodeMix(ColorMixMode mode, Color32 color) noexcept {
    MixVector out{};
    if (mode == ColorMixMode::Regular) {
        out[0] = color.r;
        out[1] = color.g;
        out[2] = color.b;
        return out;
    }
    const std::array<float, 3> linear = {ToLinear(color.r), ToLinear(color.g), ToLinear(color.b)};
    if (mode == ColorMixMode::Perceptual) {
        const std::array<float, 3> lms = Multiply(kRgbToLms, linear);
        for (size_t i = 0; i < 3; ++i) {
            out[i] = std::cbrt(lms[i]);
        }
        return out;
    }
    const Table& log_table = LogReflectance();
    for (int band = 0; band < kMixBands; ++band) {
        const auto& w = kBandWeights[band];
        const float reflectance = w[0] * linear[0] + w[1] * linear[1] + w[2] * linear[2];
        out[band] = log_table(kReflectanceFloor + (1.0f - kReflectanceFloor) * reflectance);
    }
    return out;
}

void DecodeMix(ColorMixMode mode, const MixVector& value, std::array<double, 3>& out) noexcept {
    if (mode == ColorMixMode::Regular) {
        for (size_t i = 0; i < 3; ++i) {
            out[i] = value[i];
        }
        return;
    }
    std::array<float, 3> linear{};
    if (mode == ColorMixMode::Perceptual) {
        std::array<float, 3> lms{};
        for (size_t i = 0; i < 3; ++i) {
            lms[i] = value[i] * value[i] * value[i];
        }
        linear = Multiply(kLmsToRgb, lms);
    } else {
        const BandsToRgb& inverse = PseudoInverse();
        const Table& exp_table = ExpReflectance();
        for (int band = 0; band < kMixBands; ++band) {
            const float reflectance = exp_table(value[band]);
            for (size_t c = 0; c < 3; ++c) {
                linear[c] += inverse[c][band] * reflectance;
            }
        }
    }
    for (size_t i = 0; i < 3; ++i) {
        out[i] = ToSrgbByte(linear[i]);
    }
}

Color32 MixColors(ColorMixMode mode, Color32 a, Color32 b, double t) noexcept {
    const float weight = static_cast<float>(std::clamp(t, 0.0, 1.0));
    MixVector va = EncodeMix(mode, a);
    const MixVector vb = EncodeMix(mode, b);
    for (int i = 0; i < kMixBands; ++i) {
        va[i] += (vb[i] - va[i]) * weight;
    }
    std::array<double, 3> rgb{};
    DecodeMix(mode, va, rgb);
    const auto byte = [](double v) {
        return static_cast<uint8_t>(std::clamp(std::lround(v), 0L, 255L));
    };
    return Color32(byte(rgb[0]), byte(rgb[1]), byte(rgb[2]), a.a);
}

} // namespace Draw
