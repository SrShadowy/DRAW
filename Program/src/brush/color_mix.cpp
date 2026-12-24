#include "color_mix.hpp"
#include "color_math.hpp"
#include <algorithm>
#include <cmath>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define DRAW_COLOR_MIX_SSE2 1
#include <emmintrin.h>
#endif

namespace Draw {

namespace {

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
            const float c = static_cast<float>(i) / kSrgbByteMax;
            t[i] = (c <= kSrgbKnee) ? c / kSrgbSlope
                                    : std::pow((c + kSrgbOffset) / (1.0f + kSrgbOffset), kSrgbGamma);
        }
        return t;
    }();
    return table[value];
}

// Função tabelada em [lo, hi] com interpolação linear: pow/log/exp por pixel custavam a maior parte
// do traço. 2048 passos deixam o erro muito abaixo de 1/100 de nível de 8 bits.
class Table {
public:
    struct Entry {
        float val;
        float delta;
    };

    template <typename Fn>
    Table(float lo, float hi, Fn fn) : lo_(lo), scale_(kSteps / (hi - lo)) {
        std::array<float, kSteps + 2> raw{};
        for (int i = 0; i <= kSteps; ++i) {
            raw[i] = fn(lo + static_cast<float>(i) / scale_);
        }
        raw[kSteps + 1] = raw[kSteps];
        for (int i = 0; i <= kSteps; ++i) {
            entries_[i] = Entry{raw[i], raw[i + 1] - raw[i]};
        }
        entries_[kSteps + 1] = Entry{raw[kSteps + 1], 0.0f};
    }

    [[nodiscard]] float operator()(float x) const noexcept {
        const float pos = std::clamp((x - lo_) * scale_, 0.0f, static_cast<float>(kSteps));
        const int i = static_cast<int>(pos);
        const Entry& e = entries_[i];
        return e.val + e.delta * (pos - static_cast<float>(i));
    }

#if defined(DRAW_COLOR_MIX_SSE2)
    [[nodiscard]] __m128 Lookup4(__m128 x) const noexcept {
        const __m128 lo = _mm_set1_ps(lo_);
        const __m128 scale = _mm_set1_ps(scale_);
        const __m128 zero = _mm_setzero_ps();
        const __m128 max_step = _mm_set1_ps(static_cast<float>(kSteps));
        const __m128 pos = _mm_min_ps(_mm_max_ps(_mm_mul_ps(_mm_sub_ps(x, lo), scale), zero), max_step);
        const __m128i idx = _mm_cvttps_epi32(pos);
        const __m128 frac = _mm_sub_ps(pos, _mm_cvtepi32_ps(idx));
        alignas(16) int i[4];
        _mm_store_si128(reinterpret_cast<__m128i*>(i), idx);
        const Entry& e0 = entries_[i[0]];
        const Entry& e1 = entries_[i[1]];
        const Entry& e2 = entries_[i[2]];
        const Entry& e3 = entries_[i[3]];
        const __m128 vals = _mm_set_ps(e3.val, e2.val, e1.val, e0.val);
        const __m128 deltas = _mm_set_ps(e3.delta, e2.delta, e1.delta, e0.delta);
        return _mm_add_ps(vals, _mm_mul_ps(deltas, frac));
    }
#endif

private:
    static constexpr int kSteps = 2048;
    std::array<Entry, kSteps + 2> entries_{};
    float lo_;
    float scale_;
};

const Table& SrgbByteTable() noexcept {
    static const Table table(0.0f, 1.0f, [](float c) {
        return kSrgbByteMax * ((c <= kLinearKnee)
            ? c * kSrgbSlope
            : (1.0f + kSrgbOffset) * std::pow(c, 1.0f / kSrgbGamma) - kSrgbOffset);
    });
    return table;
}

#if !defined(DRAW_COLOR_MIX_SSE2)
float ToSrgbByte(float linear) noexcept {
    return SrgbByteTable()(linear);
}
#endif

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

#if defined(DRAW_COLOR_MIX_SSE2)
// As mesmas matrizes, arrumadas para ler quatro valores de uma vez (o que sobra é zero).
struct BandColumns {
    alignas(16) std::array<float, 8> r{};
    alignas(16) std::array<float, 8> g{};
    alignas(16) std::array<float, 8> b{};
};

BandColumns ColumnsOf(const std::array<std::array<float, 3>, kMixBands>& weights) noexcept {
    BandColumns out;
    for (size_t band = 0; band < kMixBands; ++band) {
        out.r[band] = weights[band][0];
        out.g[band] = weights[band][1];
        out.b[band] = weights[band][2];
    }
    return out;
}

struct alignas(16) BandRows : std::array<float, kMixBands * 4> {};

BandRows RowsOf(const BandsToRgb& inverse) noexcept {
    BandRows out{};
    for (size_t band = 0; band < kMixBands; ++band) {
        for (size_t c = 0; c < 3; ++c) {
            out[band * 4 + c] = inverse[c][band];
        }
    }
    return out;
}
#endif

} // namespace

const MixSpaceConstants& MixSpace() noexcept {
    static const MixSpaceConstants constants{kBandWeights, PseudoInverse(), kReflectanceFloor, kRgbToLms,
                                             kLmsToRgb};
    return constants;
}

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
#if defined(DRAW_COLOR_MIX_SSE2)
    // Quatro faixas por vez, com as contas do laço abaixo na mesma ordem.
    static const BandColumns weights = ColumnsOf(kBandWeights);
    const __m128 r = _mm_set1_ps(linear[0]);
    const __m128 g = _mm_set1_ps(linear[1]);
    const __m128 b = _mm_set1_ps(linear[2]);
    const __m128 floor = _mm_set1_ps(kReflectanceFloor);
    const __m128 range = _mm_set1_ps(1.0f - kReflectanceFloor);
    const auto log_of = [&](size_t at) {
        const __m128 reflectance = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_load_ps(&weights.r[at]), r),
                                                         _mm_mul_ps(_mm_load_ps(&weights.g[at]), g)),
                                              _mm_mul_ps(_mm_load_ps(&weights.b[at]), b));
        return log_table.Lookup4(_mm_add_ps(floor, _mm_mul_ps(range, reflectance)));
    };
    _mm_storeu_ps(out.data(), log_of(0));
    _mm_storel_pi(reinterpret_cast<__m64*>(out.data() + 4), log_of(4));
#else
    for (int band = 0; band < kMixBands; ++band) {
        const auto& w = kBandWeights[band];
        const float reflectance = w[0] * linear[0] + w[1] * linear[1] + w[2] * linear[2];
        out[band] = log_table(kReflectanceFloor + (1.0f - kReflectanceFloor) * reflectance);
    }
#endif
    return out;
}

void DecodeMix(ColorMixMode mode, const MixVector& value, std::array<double, 3>& out) noexcept {
    MixRgb rgb;
    DecodeMix(mode, value, rgb);
    out = {rgb[0], rgb[1], rgb[2]};
}

void DecodeMix(ColorMixMode mode, const MixVector& value, MixRgb& out) noexcept {
    if (mode == ColorMixMode::Regular) {
        std::copy_n(value.begin(), 3, out.begin());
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
#if defined(DRAW_COLOR_MIX_SSE2)
        const __m128 v0 = _mm_loadu_ps(value.data());
        const __m128 v1 = _mm_set_ps(0.0f, 0.0f, value[5], value[4]);
        alignas(16) float refl[8];
        _mm_store_ps(refl, exp_table.Lookup4(v0));
        _mm_store_ps(refl + 4, exp_table.Lookup4(v1));
        // As três cores somam juntas, faixa a faixa, na ordem do laço de baixo.
        static const BandRows rows = RowsOf(inverse);
        __m128 sum = _mm_setzero_ps();
        for (size_t band = 0; band < kMixBands; ++band) {
            sum = _mm_add_ps(sum, _mm_mul_ps(_mm_load_ps(&rows[band * 4]), _mm_set1_ps(refl[band])));
        }
        _mm_store_ps(out.data(), SrgbByteTable().Lookup4(sum));
        return;
#else
        for (int band = 0; band < kMixBands; ++band) {
            const float reflectance = exp_table(value[band]);
            for (size_t c = 0; c < 3; ++c) {
                linear[c] += inverse[c][band] * reflectance;
            }
        }
#endif
    }
#if defined(DRAW_COLOR_MIX_SSE2)
    const __m128 lin_v = _mm_set_ps(0.0f, linear[2], linear[1], linear[0]);
    _mm_store_ps(out.data(), SrgbByteTable().Lookup4(lin_v));
#else
    for (size_t i = 0; i < 3; ++i) {
        out[i] = ToSrgbByte(linear[i]);
    }
#endif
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
