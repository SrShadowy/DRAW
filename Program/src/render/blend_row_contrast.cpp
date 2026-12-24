#include "blend_row_composite.hpp"

// Exclusão, Luz brilhante, Luz do pino, Mistura sólida, Subtrair e Dividir em 4 pixels por vez: as
// funções Mix* de BlendMath, canal a canal, em inteiros (test_blend_row_modes compara as duas).

#if defined(DRAW_BLEND_SEPARABLE_SSE2)

namespace Draw {

namespace {

using namespace BlendRowSse2;

struct ExclusionFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept {
        return Div255(_mm_add_epi32(_mm_mullo_epi16(d, Invert(s)), _mm_mullo_epi16(s, Invert(d))));
    }
};

// n * 255 / m limitado a 255; m == 0 dá 0 se n for 0, senão 255.
inline __m128i Ratio(__m128i n, __m128i m) noexcept {
    const __m128i zero = _mm_setzero_si128();
    const __m128i full = _mm_set1_epi32(kChannelMax);
    const __m128i no_divisor = _mm_andnot_si128(_mm_cmpeq_epi32(n, zero), full);
    return Select(_mm_cmpeq_epi32(m, zero), no_divisor, DivideClamped(_mm_mullo_epi16(n, full), m));
}

struct VividLightFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept {
        const __m128i is_dark = _mm_cmplt_epi32(s, _mm_set1_epi32(kHalfChannel));
        const __m128i burned = Invert(Ratio(Invert(d), _mm_slli_epi32(s, 1)));
        return Select(is_dark, burned, Ratio(d, _mm_slli_epi32(Invert(s), 1)));
    }
};

struct PinLightFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept {
        const __m128i twice = _mm_slli_epi32(s, 1);
        const __m128i floor = _mm_max_epi16(_mm_sub_epi16(twice, _mm_set1_epi32(kChannelMax)), _mm_setzero_si128());
        return _mm_max_epi16(floor, _mm_min_epi16(d, twice));
    }
};

struct HardMixFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept {
        const __m128i full = _mm_set1_epi32(kChannelMax);
        return _mm_and_si128(_mm_cmpgt_epi32(_mm_add_epi32(d, s), full), full);
    }
};

struct SubtractFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept { return _mm_subs_epu16(d, s); }
};

struct DivideFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept { return Ratio(d, s); }
};

} // namespace

FastRowFn ContrastRowFor(BlendMode mode) noexcept {
    switch (mode) {
        case BlendMode::Exclusion:
            return &CompositeRow<ExclusionFn>;
        case BlendMode::VividLight:
            return &CompositeRow<VividLightFn>;
        case BlendMode::PinLight:
            return &CompositeRow<PinLightFn>;
        case BlendMode::HardMix:
            return &CompositeRow<HardMixFn>;
        case BlendMode::Subtract:
            return &CompositeRow<SubtractFn>;
        case BlendMode::Divide:
            return &CompositeRow<DivideFn>;
        default:
            return nullptr;
    }
}

} // namespace Draw

#endif
