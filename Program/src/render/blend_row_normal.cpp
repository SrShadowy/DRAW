#include "blend_row_normal.hpp"
#include "../core/effects/blend_modes.hpp"

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define DRAW_BLEND_ROW_SSE2 1
#include <emmintrin.h>
#endif

namespace Draw {

void BlendNormalRowReference(Color32* dst, const Color32* src, size_t count, float opacity) noexcept {
    if (opacity >= BlendMath::kUnitF) {
        for (size_t i = 0; i < count; ++i) {
            const Color32 s = src[i];
            if (s.a == 255) {
                dst[i] = s;
            } else if (s.a != 0) {
                dst[i] = BlendMath::BlendNormal(dst[i], s, opacity);
            }
        }
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        const Color32 s = src[i];
        if (s.a == 0) {
            continue;
        }
        dst[i] = BlendMath::BlendNormal(dst[i], s, opacity);
    }
}

#if defined(DRAW_BLEND_ROW_SSE2)

namespace {

constexpr size_t kPixelsPerStep = 4;
constexpr int kAllLanesMask = 0xFFFF;   // _mm_movemask_epi8 com as 4 pistas verdadeiras
constexpr int kChannelMask = 0xFF;
constexpr int kOpaqueAlpha = 255;
constexpr int kRedShift = 0;
constexpr int kGreenShift = 8;
constexpr int kBlueShift = 16;
constexpr int kAlphaShift = 24;
constexpr int kColorMask = 0x00FFFFFF;
constexpr float kMaxChannelF = static_cast<float>(kOpaqueAlpha);
constexpr float kRoundHalfF = BlendMath::kUnitF / 2;

static_assert(sizeof(Color32) == sizeof(uint32_t), "Color32 precisa ter 4 bytes (r, g, b, a)");

inline __m128i Select(__m128i mask, __m128i if_true, __m128i if_false) noexcept {
    return _mm_or_si128(_mm_and_si128(mask, if_true), _mm_andnot_si128(mask, if_false));
}

inline bool AllLanes(__m128i mask) noexcept {
    return _mm_movemask_epi8(mask) == kAllLanesMask;
}

inline __m128 ChannelAsFloat(__m128i pixels, int shift) noexcept {
    const __m128i channel = _mm_and_si128(_mm_srli_epi32(pixels, shift), _mm_set1_epi32(kChannelMask));
    return _mm_cvtepi32_ps(channel);
}

// O corte em 0..255 e a conversão para inteiro (truncando) da referência, nas 4 pistas.
inline __m128i ClampToChannel(__m128 value) noexcept {
    const __m128 clamped = _mm_min_ps(_mm_max_ps(value, _mm_setzero_ps()), _mm_set1_ps(kMaxChannelF));
    return _mm_cvttps_epi32(clamped);
}

// Os fatores de BlendMath::BlendNormal para 4 pixels.
struct NormalFactors {
    __m128 sa;
    __m128 da_inv_sa;
    __m128 inv_out_a;
};

inline __m128i BlendChannel(__m128i src, __m128i dst, int shift, const NormalFactors& f) noexcept {
    const __m128 src_part = _mm_mul_ps(ChannelAsFloat(src, shift), f.sa);
    const __m128 dst_part = _mm_mul_ps(ChannelAsFloat(dst, shift), f.da_inv_sa);
    const __m128 mixed = _mm_mul_ps(_mm_add_ps(src_part, dst_part), f.inv_out_a);
    const __m128i channel = ClampToChannel(_mm_add_ps(mixed, _mm_set1_ps(kRoundHalfF)));
    return _mm_slli_epi32(channel, shift);
}

// A conta geral de BlendMath::BlendNormal em 4 pixels, para opacidade em (0, 1]. Os atalhos da
// referência não precisam de caminho próprio aqui, porque a conta geral dá o mesmo valor:
//  - destino opaco: da == 1 e out_a == 1 exatos, então o peso do destino é inv_sa e nada é dividido;
//  - origem opaca com opacidade 1: sa == 1 e inv_sa == 0 exatos, o resultado é a própria origem.
// O destino vazio tem caminho próprio (a cor é a da origem, sem passar pela divisão).
inline __m128i BlendNormalStep(__m128i src, __m128i dst, __m128 opacity) noexcept {
    const __m128 one = _mm_set1_ps(BlendMath::kUnitF);
    const __m128 inv255 = _mm_set1_ps(BlendMath::kInv255);
    const __m128i src_alpha = _mm_srli_epi32(src, kAlphaShift);
    const __m128i dst_alpha = _mm_srli_epi32(dst, kAlphaShift);

    const __m128 sa = _mm_mul_ps(_mm_mul_ps(_mm_cvtepi32_ps(src_alpha), inv255), opacity);
    const __m128 inv_sa = _mm_sub_ps(one, sa);
    const __m128 da = _mm_mul_ps(_mm_cvtepi32_ps(dst_alpha), inv255);
    const __m128 da_inv_sa = _mm_mul_ps(da, inv_sa);
    const __m128 out_a = _mm_add_ps(sa, da_inv_sa);

    NormalFactors factors;
    factors.sa = sa;
    factors.da_inv_sa = da_inv_sa;
    factors.inv_out_a = _mm_div_ps(one, out_a);

    const __m128i red = BlendChannel(src, dst, kRedShift, factors);
    const __m128i green = BlendChannel(src, dst, kGreenShift, factors);
    const __m128i blue = BlendChannel(src, dst, kBlueShift, factors);
    const __m128i color = _mm_or_si128(_mm_or_si128(red, green), blue);

    // Com o destino vazio, out_a == sa: o mesmo alfa que a referência calcula nesse caso.
    const __m128i alpha = ClampToChannel(
        _mm_add_ps(_mm_mul_ps(out_a, _mm_set1_ps(kMaxChannelF)), _mm_set1_ps(kRoundHalfF)));
    const __m128i alpha_bits = _mm_slli_epi32(alpha, kAlphaShift);
    __m128i result = _mm_or_si128(color, alpha_bits);

    const __m128i dst_empty = _mm_cmpeq_epi32(dst_alpha, _mm_setzero_si128());
    const __m128i src_color = _mm_and_si128(src, _mm_set1_epi32(kColorMask));
    result = Select(dst_empty, _mm_or_si128(src_color, alpha_bits), result);

    // Sem cobertura da origem (alfa 0), o destino fica como está.
    const __m128i no_source = _mm_castps_si128(_mm_cmple_ps(sa, _mm_setzero_ps()));
    return Select(no_source, dst, result);
}

} // namespace

void BlendNormalRow(Color32* dst, const Color32* src, size_t count, float opacity) noexcept {
    if (opacity <= BlendMath::kZeroF) {
        return;
    }
    // Opacidade de camada vai de 0 a 1. Fora disso as igualdades de BlendNormalStep não valem.
    if (opacity > BlendMath::kUnitF) {
        BlendNormalRowReference(dst, src, count, opacity);
        return;
    }
    const bool is_layer_opaque = (opacity >= BlendMath::kUnitF);
    const __m128 opacity_ps = _mm_set1_ps(opacity);
    const __m128i zero = _mm_setzero_si128();
    const __m128i opaque_alpha = _mm_set1_epi32(kOpaqueAlpha);

    size_t i = 0;
    for (; i + kPixelsPerStep <= count; i += kPixelsPerStep) {
        const __m128i s = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
        const __m128i src_alpha = _mm_srli_epi32(s, kAlphaShift);
        if (AllLanes(_mm_cmpeq_epi32(src_alpha, zero))) {
            continue;
        }
        __m128i* out = reinterpret_cast<__m128i*>(dst + i);
        if (is_layer_opaque && AllLanes(_mm_cmpeq_epi32(src_alpha, opaque_alpha))) {
            _mm_storeu_si128(out, s);
            continue;
        }
        const __m128i d = _mm_loadu_si128(out);
        _mm_storeu_si128(out, BlendNormalStep(s, d, opacity_ps));
    }
    BlendNormalRowReference(dst + i, src + i, count - i, opacity);
}

#else

void BlendNormalRow(Color32* dst, const Color32* src, size_t count, float opacity) noexcept {
    BlendNormalRowReference(dst, src, count, opacity);
}

#endif

} // namespace Draw
