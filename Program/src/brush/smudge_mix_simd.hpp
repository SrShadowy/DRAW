#pragma once

#include "smudge_mix.hpp"

// As contas por célula do patch de mistura, quatro valores por vez em SSE2. Cada valor passa pelas mesmas
// contas, na mesma ordem, do laço escalar que serve às outras plataformas: os pixels saem idênticos.

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define DRAW_MIX_INK_SSE2 1
#include <emmintrin.h>
#endif

namespace Draw {

#if defined(DRAW_MIX_INK_SSE2)

// Os sete valores de uma célula: lo = faixas 0 a 3, hi = faixas 4 e 5 e a quantidade (a última posição é zero).
// Os trechos não se sobrepõem de propósito: reler um valor que duas gravações dividem faz o processador
// esperar as duas (custava 43% do tempo do carimbo).
struct MixInkLanes {
    __m128 lo;
    __m128 hi;
};
inline constexpr size_t kMixInkHiAt = 4;
inline constexpr size_t kMixInkAmountAt = kMixBands;
static_assert(sizeof(MixInk) == (kMixBands + 1) * sizeof(float));

[[nodiscard]] inline __m128 LoadPair(const float* at) noexcept {
    return _mm_castsi128_ps(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(at)));
}

[[nodiscard]] inline MixInkLanes LoadLanes(const MixInk& ink) noexcept {
    const float* at = reinterpret_cast<const float*>(&ink);
    return {_mm_loadu_ps(at), _mm_movelh_ps(LoadPair(at + kMixInkHiAt), _mm_load_ss(at + kMixInkAmountAt))};
}

inline void StoreLanes(MixInk& ink, const MixInkLanes& lanes) noexcept {
    float* at = reinterpret_cast<float*>(&ink);
    _mm_storeu_ps(at, lanes.lo);
    _mm_storel_epi64(reinterpret_cast<__m128i*>(at + kMixInkHiAt), _mm_castps_si128(lanes.hi));
    _mm_store_ss(at + kMixInkAmountAt, _mm_movehl_ps(lanes.hi, lanes.hi));
}

// Cor codificada com quantidade 1: multiplicada pelo peso, dá a tinta ponderada.
[[nodiscard]] inline MixInkLanes LoadUnitInk(const MixVector& value) noexcept {
    return {_mm_loadu_ps(value.data()), _mm_movelh_ps(LoadPair(value.data() + kMixInkHiAt), _mm_set_ss(1.0f))};
}

// Soma de tinta ponderada que fica nos registradores enquanto a célula é percorrida.
class MixInkSum {
public:
    explicit MixInkSum(const MixInk& start) noexcept : total_(LoadLanes(start)) {}
    // += value · weight, e a quantidade += weight.
    void Add(const MixVector& value, float weight) noexcept {
        const MixInkLanes unit = LoadUnitInk(value);
        const __m128 w = _mm_set1_ps(weight);
        total_.lo = _mm_add_ps(total_.lo, _mm_mul_ps(unit.lo, w));
        total_.hi = _mm_add_ps(total_.hi, _mm_mul_ps(unit.hi, w));
    }
    void Store(MixInk& out) const noexcept { StoreLanes(out, total_); }

private:
    MixInkLanes total_;
};

// acc = acc · keep + value · weight, e a quantidade = a · keep + weight.
inline void KeepAndAddWeighted(MixInk& acc, float keep, const MixVector& value, float weight) noexcept {
    const MixInkLanes old = LoadLanes(acc);
    const MixInkLanes unit = LoadUnitInk(value);
    const __m128 k = _mm_set1_ps(keep);
    const __m128 w = _mm_set1_ps(weight);
    StoreLanes(acc, {_mm_add_ps(_mm_mul_ps(old.lo, k), _mm_mul_ps(unit.lo, w)),
                     _mm_add_ps(_mm_mul_ps(old.hi, k), _mm_mul_ps(unit.hi, w))});
}

// acc = acc · keep + (sum / area) · fresh.
inline void KeepAndAddMean(MixInk& acc, float keep, const MixInk& sum, float area, float fresh) noexcept {
    const MixInkLanes old = LoadLanes(acc);
    const MixInkLanes total = LoadLanes(sum);
    const __m128 k = _mm_set1_ps(keep);
    const __m128 n = _mm_set1_ps(area);
    const __m128 f = _mm_set1_ps(fresh);
    StoreLanes(acc, {_mm_add_ps(_mm_mul_ps(old.lo, k), _mm_mul_ps(_mm_div_ps(total.lo, n), f)),
                     _mm_add_ps(_mm_mul_ps(old.hi, k), _mm_mul_ps(_mm_div_ps(total.hi, n), f))});
}

// Bilerp (smudge_source.hpp) dos sete valores.
[[nodiscard]] inline MixInk BilerpInk(const BilinearTap& tap, const MixInk& c00, const MixInk& c01,
                                      const MixInk& c10, const MixInk& c11) noexcept {
    const __m128 tx = _mm_set1_ps(tap.tx);
    const __m128 ty = _mm_set1_ps(tap.ty);
    const auto mix = [&](__m128 v00, __m128 v01, __m128 v10, __m128 v11) {
        const __m128 top = _mm_add_ps(v00, _mm_mul_ps(_mm_sub_ps(v01, v00), tx));
        const __m128 bottom = _mm_add_ps(v10, _mm_mul_ps(_mm_sub_ps(v11, v10), tx));
        return _mm_add_ps(top, _mm_mul_ps(_mm_sub_ps(bottom, top), ty));
    };
    const MixInkLanes v00 = LoadLanes(c00);
    const MixInkLanes v01 = LoadLanes(c01);
    const MixInkLanes v10 = LoadLanes(c10);
    const MixInkLanes v11 = LoadLanes(c11);
    MixInk out;
    StoreLanes(out, {mix(v00.lo, v01.lo, v10.lo, v11.lo), mix(v00.hi, v01.hi, v10.hi, v11.hi)});
    return out;
}

#else

class MixInkSum {
public:
    explicit MixInkSum(const MixInk& start) noexcept : total_(start) {}
    void Add(const MixVector& value, float weight) noexcept {
        total_.a += weight;
        for (int b = 0; b < kMixBands; ++b) {
            total_.c[b] += value[b] * weight;
        }
    }
    void Store(MixInk& out) const noexcept { out = total_; }

private:
    MixInk total_;
};

inline void KeepAndAddWeighted(MixInk& acc, float keep, const MixVector& value, float weight) noexcept {
    acc.a = acc.a * keep + weight;
    for (int b = 0; b < kMixBands; ++b) {
        acc.c[b] = acc.c[b] * keep + value[b] * weight;
    }
}

inline void KeepAndAddMean(MixInk& acc, float keep, const MixInk& sum, float area, float fresh) noexcept {
    acc.a = acc.a * keep + (sum.a / area) * fresh;
    for (int b = 0; b < kMixBands; ++b) {
        acc.c[b] = acc.c[b] * keep + (sum.c[b] / area) * fresh;
    }
}

[[nodiscard]] inline MixInk BilerpInk(const BilinearTap& tap, const MixInk& c00, const MixInk& c01,
                                      const MixInk& c10, const MixInk& c11) noexcept {
    MixInk out;
    out.a = Bilerp(tap, c00.a, c01.a, c10.a, c11.a);
    for (int b = 0; b < kMixBands; ++b) {
        out.c[b] = Bilerp(tap, c00.c[b], c01.c[b], c10.c[b], c11.c[b]);
    }
    return out;
}

#endif

} // namespace Draw
