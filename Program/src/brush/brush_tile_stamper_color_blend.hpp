#pragma once

#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_math.hpp"
#include <array>
#include <bit>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define DRAW_COLOR_BLEND_SSE2 1
#include <emmintrin.h>
#endif

namespace Draw {

// Mistura da tinta do carimbo num pixel, modo Cor: destino transparente recebe a tinta pura; com a
// transparência travada só a cor anda; senão out_a = src_a + da·(1 − src_a), t = src_a / out_a e
// cada canal anda t em direção à tinta. Os quatro canais são quantizados com o mesmo dither.
//
// BlendColorPixelReference é a conta de referência, um canal por vez. BlendColorPixel faz os quatro
// canais de uma vez onde há SSE2 e usa a referência no resto. As duas dão o mesmo resultado, bit a
// bit: mesmas operações de ponto flutuante, na mesma ordem (tests/test_color_blend_pixel.cpp).
// Devolvem true se o pixel mudou.
[[nodiscard]] bool BlendColorPixelReference(const DabContext& ctx,
                                            Color32& dst,
                                            double src_a,
                                            double dither_u) noexcept;

// BlendColorPixel como o motor a compila (fora de linha), para o teste comparar com a referência.
[[nodiscard]] bool BlendColorPixelAsCompiled(const DabContext& ctx,
                                             Color32& dst,
                                             double src_a,
                                             double dither_u) noexcept;

inline constexpr int kAlphaLevels = 256;
inline constexpr double kOpaqueUnit = 1;

// alfa / 255 para cada alfa de 8 bits: a mesma divisão de sempre, fora do laço.
inline constexpr std::array<double, kAlphaLevels> kAlphaUnit = []() constexpr {
    std::array<double, kAlphaLevels> table{};
    for (size_t alpha = 0; alpha < table.size(); ++alpha) {
        table[alpha] = static_cast<double>(alpha) / kChannelMax;
    }
    return table;
}();

#if defined(DRAW_COLOR_BLEND_SSE2)

inline constexpr uint64_t kDoubleSignBit = 0x8000000000000000ull;

// QuantizeChannel em dois canais: limita a 0..255, devolve o inteiro mais próximo quando o valor já
// é inteiro (o dither não entra) e, senão, trunca valor + dither. Sai um inteiro de 32 bits por canal.
[[nodiscard]] inline __m128i QuantizeChannelPair(__m128d value, __m128d dither) noexcept {
    // A ordem dos operandos reproduz std::clamp: (v < lo) ? lo : (hi < v) ? hi : v.
    const __m128d floored = _mm_max_pd(_mm_setzero_pd(), value);
    const __m128d clamped = _mm_min_pd(_mm_set1_pd(kChannelMax), floored);

    const __m128d half = _mm_set1_pd(kHalfUnit);
    const __m128d nearest = _mm_cvtepi32_pd(_mm_cvttpd_epi32(_mm_add_pd(clamped, half)));
    const __m128d sign_bit = _mm_castsi128_pd(_mm_set1_epi64x(static_cast<long long>(kDoubleSignBit)));
    const __m128d distance = _mm_andnot_pd(sign_bit, _mm_sub_pd(clamped, nearest));
    const __m128d exact = _mm_cmplt_pd(distance, _mm_set1_pd(kQuantizeExactEpsilon));

    // Inteiro exato: trunc(valor + ½) é o próprio inteiro. Senão: trunc(valor + dither).
    const __m128d offset = _mm_or_pd(_mm_and_pd(exact, half), _mm_andnot_pd(exact, dither));
    return _mm_cvttpd_epi32(_mm_add_pd(clamped, offset));
}

// Os valores dos quatro canais antes de quantizar: (r, g) e (b, a).
struct ColorBlendValues {
    __m128d rg;
    __m128d ba;
};

// Destino transparente: tinta pura com o alfa do carimbo.
[[nodiscard]] inline ColorBlendValues InkOverEmptyPixel(const DabContext& ctx, double src_a) noexcept {
    ColorBlendValues values;
    values.rg = _mm_set_pd(ctx.ink_g, ctx.ink_r);
    values.ba = _mm_set_pd(src_a * kChannelMax, ctx.ink_b);
    return values;
}

// Destino com conteúdo: cada canal de cor anda `t` em direção à tinta e o alfa vira `alpha_value`
// (nullptr = alfa travado: fica o do destino, que é inteiro e quantiza para ele mesmo).
[[nodiscard]] inline ColorBlendValues InkTowardPixel(const DabContext& ctx,
                                                     Color32 dst,
                                                     double t,
                                                     const double* alpha_value) noexcept {
    const __m128i zero = _mm_setzero_si128();
    const __m128i bytes = _mm_cvtsi32_si128(static_cast<int>(std::bit_cast<uint32_t>(dst)));
    const __m128i channels = _mm_unpacklo_epi16(_mm_unpacklo_epi8(bytes, zero), zero);
    const __m128d dst_rg = _mm_cvtepi32_pd(channels);
    const __m128d dst_ba = _mm_cvtepi32_pd(_mm_unpackhi_epi64(channels, channels));

    const __m128d step = _mm_set1_pd(t);
    const __m128d ink_rg = _mm_set_pd(ctx.ink_g, ctx.ink_r);
    const __m128d ink_b = _mm_set1_pd(ctx.ink_b);

    ColorBlendValues values;
    values.rg = _mm_add_pd(dst_rg, _mm_mul_pd(_mm_sub_pd(ink_rg, dst_rg), step));
    const __m128d moved_b = _mm_add_pd(dst_ba, _mm_mul_pd(_mm_sub_pd(ink_b, dst_ba), step));
    // Canal alto do par (b, a): o alfa não anda em direção à tinta.
    const __m128d alpha = (alpha_value != nullptr) ? _mm_set1_pd(*alpha_value) : dst_ba;
    values.ba = _mm_move_sd(alpha, moved_b);
    return values;
}

[[nodiscard]] inline bool StoreQuantizedPixel(const ColorBlendValues& values,
                                              double dither_u,
                                              Color32& dst) noexcept {
    const __m128d dither = _mm_set1_pd(dither_u);
    const __m128i quantized = _mm_unpacklo_epi64(QuantizeChannelPair(values.rg, dither),
                                                 QuantizeChannelPair(values.ba, dither));
    const __m128i words = _mm_packs_epi32(quantized, quantized);
    const uint32_t result = static_cast<uint32_t>(_mm_cvtsi128_si32(_mm_packus_epi16(words, words)));
    if (result == std::bit_cast<uint32_t>(dst)) {
        return false;
    }
    dst = std::bit_cast<Color32>(result);
    return true;
}

[[nodiscard]] inline bool BlendColorPixel(const DabContext& ctx,
                                          Color32& dst,
                                          double src_a,
                                          double dither_u) noexcept {
    if (dst.a == 0) {
        if (ctx.lock_alpha) return false;
        return StoreQuantizedPixel(InkOverEmptyPixel(ctx, src_a), dither_u, dst);
    }
    if (ctx.lock_alpha) {
        return StoreQuantizedPixel(InkTowardPixel(ctx, dst, src_a, nullptr), dither_u, dst);
    }

    const double da = kAlphaUnit[dst.a];
    const double inv = da * (kOpaqueUnit - src_a);
    const double out_a = src_a + inv;
    if (!(out_a > kMinComposeAlpha)) return false;

    const double t = src_a / out_a;
    const double alpha_value = out_a * kChannelMax;
    return StoreQuantizedPixel(InkTowardPixel(ctx, dst, t, &alpha_value), dither_u, dst);
}

#else

[[nodiscard]] inline bool BlendColorPixel(const DabContext& ctx,
                                          Color32& dst,
                                          double src_a,
                                          double dither_u) noexcept {
    return BlendColorPixelReference(ctx, dst, src_a, dither_u);
}

#endif

} // namespace Draw
