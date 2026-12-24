#pragma once

// A máquina de 4 pixels por vez (SSE2) dos modos em que cada canal sai de uma conta só dos dois canais:
// as contas inteiras de um canal e a composição com alfa em volta delas. Só para os .cpp que definem os
// modos (blend_row_separable.cpp e blend_row_contrast.cpp); sem SSE2 o cabeçalho fica vazio.

#include "blend_row_separable.hpp"
#include "../core/effects/blend_modes.hpp"

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define DRAW_BLEND_SEPARABLE_SSE2 1
#include <emmintrin.h>

namespace Draw {

using FastRowFn = void (*)(BlendMode, Color32*, const Color32*, size_t, float) noexcept;

// Exclusão, Luz brilhante, Luz do pino, Mistura sólida, Subtrair e Dividir (blend_row_contrast.cpp);
// nullptr para os outros modos.
[[nodiscard]] FastRowFn ContrastRowFor(BlendMode mode) noexcept;

namespace BlendRowSse2 {

constexpr size_t kPixelsPerStep = 4;
constexpr int kAllLanesMask = 0xFFFF;   // _mm_movemask_epi8 com as 4 pistas verdadeiras
constexpr int kChannelMask = 0xFF;
constexpr int kChannelMax = 255;
constexpr int kHalfChannel = 128;       // limiar de Sobrepor e Luz Direta
constexpr int kRedShift = 0;
constexpr int kGreenShift = 8;
constexpr int kBlueShift = 16;
constexpr int kAlphaShift = 24;
constexpr int kColorMask = 0x00FFFFFF;
constexpr float kMaxChannelF = static_cast<float>(kChannelMax);
constexpr float kRoundHalfF = BlendMath::kUnitF / 2;
constexpr float kTwoF = BlendMath::kUnitF + BlendMath::kUnitF;
// x / 255 exato para 0 <= x <= 65535: (x * 0x8081) >> 23, como metade alta de 16 bits (>> 16) e mais 7.
constexpr short kDiv255Multiplier = static_cast<short>(0x8081);
constexpr int kDiv255ExtraShift = 7;

// As contas inteiras abaixo trabalham com um canal (0..255) na palavra baixa de cada pista de 32 bits.

inline __m128i Div255(__m128i value) noexcept {
    return _mm_srli_epi16(_mm_mulhi_epu16(value, _mm_set1_epi16(kDiv255Multiplier)), kDiv255ExtraShift);
}

inline __m128i Invert(__m128i channel) noexcept {
    return _mm_sub_epi32(_mm_set1_epi32(kChannelMax), channel);
}

inline __m128i Select(__m128i mask, __m128i if_true, __m128i if_false) noexcept {
    return _mm_or_si128(_mm_and_si128(mask, if_true), _mm_andnot_si128(mask, if_false));
}

// (2 * a * b) / 255. Só vale quando 2 * a * b cabe em 16 bits (um dos dois abaixo de 128).
inline __m128i DoubleProduct(__m128i a, __m128i b) noexcept {
    return Div255(_mm_mullo_epi16(_mm_slli_epi32(a, 1), b));
}

// O corte em 0..255 e a conversão para inteiro (truncando) da referência, nas 4 pistas.
inline __m128i ClampToChannel(__m128 value) noexcept {
    const __m128 clamped = _mm_min_ps(_mm_max_ps(value, _mm_setzero_ps()), _mm_set1_ps(kMaxChannelF));
    return _mm_cvttps_epi32(clamped);
}

// Divisão inteira n / m (truncada) limitada a 255, para 0 <= n <= 65535 e 1 <= m <= 255. O quociente
// em float, arredondado, nunca atravessa um inteiro: se n / m não é inteiro, fica a pelo menos 1/255
// do inteiro seguinte. Com m == 0 a pista sai errada e quem chama a descarta.
inline __m128i DivideClamped(__m128i numerator, __m128i denominator) noexcept {
    const __m128 quotient = _mm_div_ps(_mm_cvtepi32_ps(numerator), _mm_cvtepi32_ps(denominator));
    return _mm_cvttps_epi32(_mm_min_ps(quotient, _mm_set1_ps(kMaxChannelF)));
}

template <typename BlendFn>
constexpr bool kFadesBeforeClamp = requires { BlendFn::kFadeThenClamp; };

inline __m128i Channel(__m128i pixels, int shift) noexcept {
    return _mm_and_si128(_mm_srli_epi32(pixels, shift), _mm_set1_epi32(kChannelMask));
}

// Os pesos de BlendMath::CompositeWithAlpha para 4 pixels.
struct CompositeWeights {
    __m128 empty;       // sa * (1 - da): a origem onde o destino não cobre
    __m128 blend;       // sa * da: a mistura onde os dois cobrem
    __m128 dst;         // da * (1 - sa): o destino onde a origem não cobre
    __m128 inv_out_a;
    __m128 sa;          // cobertura da origem (alfa * opacidade), para os modos Faded
    __m128 da;
};

template <typename BlendFn>
inline __m128i CompositeChannel(__m128i src, __m128i dst, int shift, const CompositeWeights& w) noexcept {
    const __m128i s = Channel(src, shift);
    const __m128i d = Channel(dst, shift);
    const __m128 src_part = _mm_mul_ps(w.empty, _mm_cvtepi32_ps(s));
    __m128 sum;
    if constexpr (kFadesBeforeClamp<BlendFn>) {
        const __m128 faded = BlendFn::Faded(_mm_cvtepi32_ps(d), _mm_cvtepi32_ps(s), w.sa);
        sum = _mm_add_ps(src_part, _mm_mul_ps(w.da, faded));
    } else {
        const __m128 blend_part = _mm_mul_ps(w.blend, _mm_cvtepi32_ps(BlendFn::Mix(d, s)));
        const __m128 dst_part = _mm_mul_ps(w.dst, _mm_cvtepi32_ps(d));
        sum = _mm_add_ps(_mm_add_ps(src_part, blend_part), dst_part);
    }
    const __m128 value = _mm_add_ps(_mm_mul_ps(sum, w.inv_out_a), _mm_set1_ps(kRoundHalfF));
    return _mm_slli_epi32(ClampToChannel(value), shift);
}

// BlendMath::CompositeWithAlpha em 4 pixels: as mesmas operações de ponto flutuante, na mesma ordem.
// Vale para qualquer opacidade acima de zero (a referência não tem atalho que dependa dela).
template <typename BlendFn>
inline __m128i CompositeStep(__m128i src, __m128i dst, __m128 opacity) noexcept {
    const __m128 one = _mm_set1_ps(BlendMath::kUnitF);
    const __m128 inv255 = _mm_set1_ps(BlendMath::kInv255);
    const __m128i dst_alpha = _mm_srli_epi32(dst, kAlphaShift);
    const __m128 sa = _mm_mul_ps(_mm_mul_ps(_mm_cvtepi32_ps(_mm_srli_epi32(src, kAlphaShift)), inv255), opacity);
    const __m128 da = _mm_mul_ps(_mm_cvtepi32_ps(dst_alpha), inv255);
    const __m128 inv_sa = _mm_sub_ps(one, sa);
    const __m128 out_a = _mm_add_ps(sa, _mm_mul_ps(da, inv_sa));

    CompositeWeights weights;
    weights.inv_out_a = _mm_div_ps(one, out_a);
    weights.empty = _mm_mul_ps(sa, _mm_sub_ps(one, da));
    weights.blend = _mm_mul_ps(sa, da);
    weights.dst = _mm_mul_ps(da, inv_sa);
    weights.sa = sa;
    weights.da = da;

    const __m128i red = CompositeChannel<BlendFn>(src, dst, kRedShift, weights);
    const __m128i green = CompositeChannel<BlendFn>(src, dst, kGreenShift, weights);
    const __m128i blue = CompositeChannel<BlendFn>(src, dst, kBlueShift, weights);
    const __m128i color = _mm_or_si128(_mm_or_si128(red, green), blue);

    // Com o destino vazio, out_a == sa: o mesmo alfa que a referência calcula nesse caso.
    const __m128i alpha = ClampToChannel(
        _mm_add_ps(_mm_mul_ps(out_a, _mm_set1_ps(kMaxChannelF)), _mm_set1_ps(kRoundHalfF)));
    const __m128i alpha_bits = _mm_slli_epi32(alpha, kAlphaShift);
    __m128i result = _mm_or_si128(color, alpha_bits);

    // Destino vazio: a cor é a da origem, sem mistura.
    const __m128i dst_empty = _mm_cmpeq_epi32(dst_alpha, _mm_setzero_si128());
    const __m128i src_color = _mm_and_si128(src, _mm_set1_epi32(kColorMask));
    result = Select(dst_empty, _mm_or_si128(src_color, alpha_bits), result);

    // Sem cobertura da origem (alfa 0), o destino fica como está.
    const __m128i no_source = _mm_castps_si128(_mm_cmple_ps(sa, _mm_setzero_ps()));
    return Select(no_source, dst, result);
}

template <typename BlendFn>
void CompositeRow(BlendMode mode, Color32* dst, const Color32* src, size_t count, float opacity) noexcept {
    const __m128 opacity_ps = _mm_set1_ps(opacity);
    const __m128i zero = _mm_setzero_si128();
    size_t i = 0;
    for (; i + kPixelsPerStep <= count; i += kPixelsPerStep) {
        const __m128i s = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
        const __m128i src_empty = _mm_cmpeq_epi32(_mm_srli_epi32(s, kAlphaShift), zero);
        if (_mm_movemask_epi8(src_empty) == kAllLanesMask) {
            continue;
        }
        __m128i* out = reinterpret_cast<__m128i*>(dst + i);
        _mm_storeu_si128(out, CompositeStep<BlendFn>(s, _mm_loadu_si128(out), opacity_ps));
    }
    BlendModeRowReference(mode, dst + i, src + i, count - i, opacity);
}

} // namespace BlendRowSse2

} // namespace Draw

#endif
