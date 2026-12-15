// Modos que trocam a cor da origem e depois mesclam como o Normal: Cor (a origem passa a ter a
// luminância do destino), Matiz (a matiz da origem com a saturação e a luminância do destino) e
// Limiar 1-bit (a origem vira preto ou branco). A cor nova é calculada 4
// pixels por vez (SSE2) numa linha à parte e a mesclagem é a do Normal (BlendNormalRow), que já é
// igual, bit a bit, a BlendMath::BlendNormal. Separado de blend_row_separable.cpp (teto G5).

#include "blend_row_recolor.hpp"
#include "blend_row_normal.hpp"
#include "../core/effects/blend_modes.hpp"
#include "../core/tiles/tile.hpp"

#include <algorithm>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define DRAW_BLEND_RECOLOR_SSE2 1
#include <emmintrin.h>
#endif

namespace Draw {

#if defined(DRAW_BLEND_RECOLOR_SSE2)

namespace {

constexpr size_t kPixelsPerStep = 4;
constexpr int kChannelMask = 0xFF;
constexpr int kChannelMax = 255;
constexpr int kGreenShift = 8;
constexpr int kBlueShift = 16;
constexpr int kAlphaShift = 24;
constexpr int kColorMask = 0x00FFFFFF;
constexpr int kOpaqueBlack = static_cast<int>(0xFF000000u);   // Color32(0, 0, 0, 255) na memória
constexpr int kOpaqueWhite = -1;                             // Color32(255, 255, 255, 255)
constexpr float kMaxChannelF = static_cast<float>(kChannelMax);

inline __m128i Select(__m128i mask, __m128i if_true, __m128i if_false) noexcept {
    return _mm_or_si128(_mm_and_si128(mask, if_true), _mm_andnot_si128(mask, if_false));
}

inline __m128 ChannelAsFloat(__m128i pixels, int shift) noexcept {
    return _mm_cvtepi32_ps(_mm_and_si128(_mm_srli_epi32(pixels, shift), _mm_set1_epi32(kChannelMask)));
}

// kLumaRed * r + kLumaGreen * g + kLumaBlue * b, na ordem da referência.
inline __m128 Luma(__m128 red, __m128 green, __m128 blue) noexcept {
    const __m128 red_part = _mm_mul_ps(_mm_set1_ps(BlendMath::kLumaRed), red);
    const __m128 green_part = _mm_mul_ps(_mm_set1_ps(BlendMath::kLumaGreen), green);
    const __m128 blue_part = _mm_mul_ps(_mm_set1_ps(BlendMath::kLumaBlue), blue);
    return _mm_add_ps(_mm_add_ps(red_part, green_part), blue_part);
}

// O corte em 0..255 e a conversão para inteiro (truncando, sem arredondar) de BlendMath::BlendColor.
inline __m128i ClampToChannel(__m128 value) noexcept {
    const __m128 clamped = _mm_min_ps(_mm_max_ps(value, _mm_setzero_ps()), _mm_set1_ps(kMaxChannelF));
    return _mm_cvttps_epi32(clamped);
}

// Cor: a origem com a luminância do destino. Destino vazio = a origem como está.
inline __m128i ColorSource(__m128i src, __m128i dst) noexcept {
    const __m128 src_red = ChannelAsFloat(src, 0);
    const __m128 src_green = ChannelAsFloat(src, kGreenShift);
    const __m128 src_blue = ChannelAsFloat(src, kBlueShift);
    const __m128 dst_luma = Luma(ChannelAsFloat(dst, 0), ChannelAsFloat(dst, kGreenShift),
                                 ChannelAsFloat(dst, kBlueShift));
    const __m128 delta = _mm_sub_ps(dst_luma, Luma(src_red, src_green, src_blue));
    const __m128i red = ClampToChannel(_mm_add_ps(src_red, delta));
    const __m128i green = _mm_slli_epi32(ClampToChannel(_mm_add_ps(src_green, delta)), kGreenShift);
    const __m128i blue = _mm_slli_epi32(ClampToChannel(_mm_add_ps(src_blue, delta)), kBlueShift);
    const __m128i src_alpha_bits = _mm_andnot_si128(_mm_set1_epi32(kColorMask), src);
    const __m128i recolored = _mm_or_si128(_mm_or_si128(red, green), _mm_or_si128(blue, src_alpha_bits));
    const __m128i dst_empty = _mm_cmpeq_epi32(_mm_srli_epi32(dst, kAlphaShift), _mm_setzero_si128());
    return Select(dst_empty, src, recolored);
}

inline __m128 Min3(__m128 a, __m128 b, __m128 c) noexcept { return _mm_min_ps(a, _mm_min_ps(b, c)); }
inline __m128 Max3(__m128 a, __m128 b, __m128 c) noexcept { return _mm_max_ps(a, _mm_max_ps(b, c)); }

inline __m128 SelectF(__m128 mask, __m128 if_true, __m128 if_false) noexcept {
    return _mm_or_ps(_mm_and_ps(mask, if_true), _mm_andnot_ps(mask, if_false));
}

// Os três canais de uma cor em 4 pixels, em ponto flutuante.
struct Rgb4 {
    __m128 r;
    __m128 g;
    __m128 b;
};

// Puxa a cor na direção da luminância `lum` com o fator num / den (o ClipColor de HueSource),
// só nas pistas de `mask`.
inline Rgb4 PullTowardLuma(const Rgb4& c, __m128 lum, __m128 num, __m128 den, __m128 mask) noexcept {
    auto pull = [&](__m128 ch) {
        const __m128 moved = _mm_add_ps(lum, _mm_div_ps(_mm_mul_ps(_mm_sub_ps(ch, lum), num), den));
        return SelectF(mask, moved, ch);
    };
    return {pull(c.r), pull(c.g), pull(c.b)};
}

// Matiz: BlendMath::HueSource em 4 pixels, as mesmas contas na mesma ordem.
inline __m128i HueSource(__m128i src, __m128i dst) noexcept {
    const __m128 zero = _mm_setzero_ps();
    const __m128 max_channel = _mm_set1_ps(kMaxChannelF);
    const __m128 dr = ChannelAsFloat(dst, 0);
    const __m128 dg = ChannelAsFloat(dst, kGreenShift);
    const __m128 db = ChannelAsFloat(dst, kBlueShift);
    const __m128 sat = _mm_sub_ps(Max3(dr, dg, db), Min3(dr, dg, db));
    const __m128 sr = ChannelAsFloat(src, 0);
    const __m128 sg = ChannelAsFloat(src, kGreenShift);
    const __m128 sb = ChannelAsFloat(src, kBlueShift);
    const __m128 src_min = Min3(sr, sg, sb);
    const __m128 span = _mm_sub_ps(Max3(sr, sg, sb), src_min);
    const __m128 has_span = _mm_cmpgt_ps(span, zero);
    auto set_sat = [&](__m128 c) {
        return SelectF(has_span, _mm_div_ps(_mm_mul_ps(_mm_sub_ps(c, src_min), sat), span), zero);
    };
    Rgb4 c{set_sat(sr), set_sat(sg), set_sat(sb)};

    const __m128 delta = _mm_sub_ps(Luma(dr, dg, db), Luma(c.r, c.g, c.b));
    c = {_mm_add_ps(c.r, delta), _mm_add_ps(c.g, delta), _mm_add_ps(c.b, delta)};

    const __m128 lum = Luma(c.r, c.g, c.b);
    const __m128 low = Min3(c.r, c.g, c.b);
    const __m128 high = Max3(c.r, c.g, c.b);
    c = PullTowardLuma(c, lum, lum, _mm_sub_ps(lum, low), _mm_cmplt_ps(low, zero));
    c = PullTowardLuma(c, lum, _mm_sub_ps(max_channel, lum), _mm_sub_ps(high, lum), _mm_cmpgt_ps(high, max_channel));

    const __m128 half = _mm_set1_ps(BlendMath::kUnitF / 2);
    const __m128i red = ClampToChannel(_mm_add_ps(c.r, half));
    const __m128i green = _mm_slli_epi32(ClampToChannel(_mm_add_ps(c.g, half)), kGreenShift);
    const __m128i blue = _mm_slli_epi32(ClampToChannel(_mm_add_ps(c.b, half)), kBlueShift);
    const __m128i src_alpha_bits = _mm_andnot_si128(_mm_set1_epi32(kColorMask), src);
    const __m128i recolored = _mm_or_si128(_mm_or_si128(red, green), _mm_or_si128(blue, src_alpha_bits));
    const __m128i dst_empty = _mm_cmpeq_epi32(_mm_srli_epi32(dst, kAlphaShift), _mm_setzero_si128());
    return Select(dst_empty, src, recolored);
}

// Limiar 1-bit: preto ou branco opaco pela luminância; alfa abaixo do mínimo = pixel fora.
inline __m128i BinarySource(__m128i src, __m128i /*dst*/) noexcept {
    const __m128 luma = Luma(ChannelAsFloat(src, 0), ChannelAsFloat(src, kGreenShift),
                             ChannelAsFloat(src, kBlueShift));
    const __m128i is_dark = _mm_castps_si128(_mm_cmplt_ps(luma, _mm_set1_ps(BlendMath::kBinaryLumaThreshold)));
    const __m128i binary = Select(is_dark, _mm_set1_epi32(kOpaqueBlack), _mm_set1_epi32(kOpaqueWhite));
    const __m128i too_faint = _mm_cmplt_epi32(_mm_srli_epi32(src, kAlphaShift),
                                              _mm_set1_epi32(BlendMath::kBinaryMinAlpha));
    return _mm_andnot_si128(too_faint, binary);
}

// A conta de referência da cor nova, um pixel: o que BlendMath faz antes de chamar BlendNormal.
inline Color32 ColorSourceReference(Color32 src, Color32 dst) noexcept {
    if (dst.a == 0) {
        return src;
    }
    const float lum_dst = BlendMath::kLumaRed * dst.r + BlendMath::kLumaGreen * dst.g + BlendMath::kLumaBlue * dst.b;
    const float lum_src = BlendMath::kLumaRed * src.r + BlendMath::kLumaGreen * src.g + BlendMath::kLumaBlue * src.b;
    const float delta = lum_dst - lum_src;
    return Color32(static_cast<uint8_t>(std::clamp(src.r + delta, BlendMath::kZeroF, kMaxChannelF)),
                   static_cast<uint8_t>(std::clamp(src.g + delta, BlendMath::kZeroF, kMaxChannelF)),
                   static_cast<uint8_t>(std::clamp(src.b + delta, BlendMath::kZeroF, kMaxChannelF)), src.a);
}

inline Color32 BinarySourceReference(Color32 src, Color32 /*dst*/) noexcept {
    if (src.a < BlendMath::kBinaryMinAlpha) {
        return Color32::Transparent();
    }
    const float lum = BlendMath::kLumaRed * src.r + BlendMath::kLumaGreen * src.g + BlendMath::kLumaBlue * src.b;
    return (lum < BlendMath::kBinaryLumaThreshold) ? Color32(0, 0, 0, 255) : Color32(255, 255, 255, 255);
}

// Monta a linha de origem com a cor nova (em blocos de um ladrilho) e mescla como o Normal.
template <typename StepFn, typename PixelFn>
void RecolorAndBlend(Color32* dst, const Color32* src, size_t count, float opacity, StepFn step,
                     PixelFn pixel) noexcept {
    Color32 recolored[Tile::SIZE];
    while (count > 0) {
        const size_t chunk = std::min<size_t>(count, Tile::SIZE);
        size_t i = 0;
        for (; i + kPixelsPerStep <= chunk; i += kPixelsPerStep) {
            const __m128i s = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
            const __m128i d = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst + i));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(recolored + i), step(s, d));
        }
        for (; i < chunk; ++i) {
            recolored[i] = pixel(src[i], dst[i]);
        }
        BlendNormalRow(dst, recolored, chunk, opacity);
        dst += chunk;
        src += chunk;
        count -= chunk;
    }
}

} // namespace

bool HasRecolorRow(BlendMode mode) noexcept {
    return mode == BlendMode::Color || mode == BlendMode::BinaryThreshold || mode == BlendMode::Hue;
}

void BlendRecolorRow(BlendMode mode, Color32* dst, const Color32* src, size_t count, float opacity) noexcept {
    if (mode == BlendMode::Color) {
        RecolorAndBlend(dst, src, count, opacity, &ColorSource, &ColorSourceReference);
        return;
    }
    if (mode == BlendMode::Hue) {
        RecolorAndBlend(dst, src, count, opacity, &HueSource, &BlendMath::HueSource);
        return;
    }
    RecolorAndBlend(dst, src, count, opacity, &BinarySource, &BinarySourceReference);
}

#else

bool HasRecolorRow(BlendMode) noexcept {
    return false;
}

void BlendRecolorRow(BlendMode, Color32*, const Color32*, size_t, float) noexcept {}

#endif

} // namespace Draw
