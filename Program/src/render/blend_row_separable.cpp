#include "blend_row_separable.hpp"
#include "blend_row_recolor.hpp"
#include "../core/effects/blend_modes.hpp"

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define DRAW_BLEND_SEPARABLE_SSE2 1
#include <emmintrin.h>
#endif

namespace Draw {

namespace {

// O laço de referência com a função do modo já escolhida: o desvio por modo fica fora do laço.
template <typename PixelBlend>
inline void BlendEachPixel(Color32* dst, const Color32* src, size_t count, float opacity,
                           PixelBlend blend) noexcept {
    for (size_t i = 0; i < count; ++i) {
        const Color32 s = src[i];
        if (s.a == 0) {
            continue;
        }
        dst[i] = blend(dst[i], s, opacity);
    }
}

} // namespace

// Cada caso chama a mesma função que BlendMath::Blend escolheria para o modo.
void BlendModeRowReference(BlendMode mode, Color32* dst, const Color32* src, size_t count,
                           float opacity) noexcept {
    using C = Color32;
    switch (mode) {
        case BlendMode::Multiply:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendMultiply(d, s, o); });
            return;
        case BlendMode::Screen:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendScreen(d, s, o); });
            return;
        case BlendMode::Overlay:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendOverlay(d, s, o); });
            return;
        case BlendMode::HardLight:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendHardLight(d, s, o); });
            return;
        case BlendMode::SoftLight:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendSoftLight(d, s, o); });
            return;
        case BlendMode::Luminosity:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendLuminosity(d, s, o); });
            return;
        case BlendMode::Shade:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendShade(d, s, o); });
            return;
        case BlendMode::Darken:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendDarken(d, s, o); });
            return;
        case BlendMode::Lighten:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendLighten(d, s, o); });
            return;
        case BlendMode::ColorDodge:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendColorDodge(d, s, o); });
            return;
        case BlendMode::ColorBurn:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendColorBurn(d, s, o); });
            return;
        case BlendMode::Difference:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendDifference(d, s, o); });
            return;
        case BlendMode::LinearLight:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendLinearLight(d, s, o); });
            return;
        case BlendMode::Color:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendColor(d, s, o); });
            return;
        case BlendMode::Hue:
            BlendEachPixel(dst, src, count, opacity, [](C d, C s, float o) { return BlendMath::BlendHue(d, s, o); });
            return;
        default:
            // Normal e Limiar 1-bit: a escolha fica com BlendMath::Blend.
            BlendEachPixel(dst, src, count, opacity,
                           [mode](C d, C s, float o) { return BlendMath::Blend(d, s, mode, o); });
            return;
    }
}

#if defined(DRAW_BLEND_SEPARABLE_SSE2)

namespace {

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

// Cada modo: a função de mistura de BlendMath, canal a canal, em inteiros.
struct MultiplyFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept { return Div255(_mm_mullo_epi16(d, s)); }
};
struct ScreenFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept {
        return Invert(Div255(_mm_mullo_epi16(Invert(d), Invert(s))));
    }
};
struct OverlayFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept {
        const __m128i dark = _mm_cmplt_epi32(d, _mm_set1_epi32(kHalfChannel));
        return Select(dark, DoubleProduct(d, s), Invert(DoubleProduct(Invert(d), Invert(s))));
    }
};
struct HardLightFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept {
        const __m128i dark = _mm_cmplt_epi32(s, _mm_set1_epi32(kHalfChannel));
        return Select(dark, DoubleProduct(d, s), Invert(DoubleProduct(Invert(d), Invert(s))));
    }
};
struct DarkenFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept { return _mm_min_epi16(d, s); }
};
struct LightenFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept { return _mm_max_epi16(d, s); }
};
struct DifferenceFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept {
        return _mm_sub_epi32(_mm_max_epi16(d, s), _mm_min_epi16(d, s));
    }
};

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

struct SoftLightFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept {
        const __m128 one = _mm_set1_ps(BlendMath::kUnitF);
        const __m128 max_channel = _mm_set1_ps(kMaxChannelF);
        const __m128 df = _mm_div_ps(_mm_cvtepi32_ps(d), max_channel);
        const __m128 sf = _mm_div_ps(_mm_cvtepi32_ps(s), max_channel);
        const __m128 two_sf = _mm_mul_ps(_mm_set1_ps(kTwoF), sf);
        // origem até a metade: df - (1 - 2sf) * df * (1 - df)
        const __m128 darker = _mm_sub_ps(
            df, _mm_mul_ps(_mm_mul_ps(_mm_sub_ps(one, two_sf), df), _mm_sub_ps(one, df)));
        // senão: df + (2sf - 1) * (sqrt(df) - df)
        const __m128 lighter = _mm_add_ps(
            df, _mm_mul_ps(_mm_sub_ps(two_sf, one), _mm_sub_ps(_mm_sqrt_ps(df), df)));
        const __m128 is_dark = _mm_cmple_ps(sf, _mm_set1_ps(kRoundHalfF));
        const __m128 mixed = _mm_or_ps(_mm_and_ps(is_dark, darker), _mm_andnot_ps(is_dark, lighter));
        return ClampToChannel(_mm_add_ps(_mm_mul_ps(mixed, max_channel), _mm_set1_ps(kRoundHalfF)));
    }
};
// Os modos de luz com a cobertura antes do corte (BlendMath::CompositeFadeThenClamp): em vez de
// Mix, têm Faded(d, s, sa) em ponto flutuante, com as contas de BlendMath::Faded* na mesma ordem.
struct ColorDodgeFn {
    static constexpr bool kFadeThenClamp = true;
    static __m128 Faded(__m128 d, __m128 s, __m128 sa) noexcept {
        const __m128 max_channel = _mm_set1_ps(kMaxChannelF);
        const __m128 faded_s = _mm_mul_ps(s, sa);
        const __m128 dodged = _mm_min_ps(
            _mm_div_ps(_mm_mul_ps(d, max_channel), _mm_sub_ps(max_channel, faded_s)), max_channel);
        const __m128 saturated = _mm_cmpge_ps(faded_s, max_channel);
        return _mm_or_ps(_mm_and_ps(saturated, max_channel), _mm_andnot_ps(saturated, dodged));
    }
};
struct LuminosityFn {
    static constexpr bool kFadeThenClamp = true;
    static __m128 Faded(__m128 d, __m128 s, __m128 sa) noexcept {
        return _mm_min_ps(_mm_add_ps(d, _mm_mul_ps(sa, s)), _mm_set1_ps(kMaxChannelF));
    }
};
struct ShadeFn {
    static constexpr bool kFadeThenClamp = true;
    static __m128 Faded(__m128 d, __m128 s, __m128 sa) noexcept {
        const __m128 max_channel = _mm_set1_ps(kMaxChannelF);
        const __m128 burned = _mm_add_ps(d, _mm_mul_ps(sa, _mm_sub_ps(s, max_channel)));
        return _mm_min_ps(_mm_max_ps(burned, _mm_setzero_ps()), max_channel);
    }
};
struct LinearLightFn {
    static constexpr bool kFadeThenClamp = true;
    static __m128 Faded(__m128 d, __m128 s, __m128 sa) noexcept {
        const __m128 max_channel = _mm_set1_ps(kMaxChannelF);
        const __m128 effect = _mm_sub_ps(_mm_add_ps(s, s), max_channel);
        const __m128 lit = _mm_add_ps(d, _mm_mul_ps(sa, effect));
        return _mm_min_ps(_mm_max_ps(lit, _mm_setzero_ps()), max_channel);
    }
};

template <typename BlendFn>
constexpr bool kFadesBeforeClamp = requires { BlendFn::kFadeThenClamp; };
struct ColorBurnFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept {
        const __m128i max_channel = _mm_set1_epi32(kChannelMax);
        const __m128i burned = Invert(DivideClamped(_mm_mullo_epi16(Invert(d), max_channel), s));
        return _mm_andnot_si128(_mm_cmpeq_epi32(s, _mm_setzero_si128()), burned);
    }
};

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

using FastRowFn = void (*)(BlendMode, Color32*, const Color32*, size_t, float) noexcept;

// A versão de 4 pixels por vez do modo, ou nullptr se ele só tem a referência. É a única lista: o
// que HasFastModeRow responde é o que BlendModeRow usa.
FastRowFn FastRowFor(BlendMode mode) noexcept {
    switch (mode) {
        case BlendMode::Multiply:
            return &CompositeRow<MultiplyFn>;
        case BlendMode::Screen:
            return &CompositeRow<ScreenFn>;
        case BlendMode::Overlay:
            return &CompositeRow<OverlayFn>;
        case BlendMode::HardLight:
            return &CompositeRow<HardLightFn>;
        case BlendMode::SoftLight:
            return &CompositeRow<SoftLightFn>;
        case BlendMode::Luminosity:
            return &CompositeRow<LuminosityFn>;
        case BlendMode::Shade:
            return &CompositeRow<ShadeFn>;
        case BlendMode::Darken:
            return &CompositeRow<DarkenFn>;
        case BlendMode::Lighten:
            return &CompositeRow<LightenFn>;
        case BlendMode::Difference:
            return &CompositeRow<DifferenceFn>;
        case BlendMode::LinearLight:
            return &CompositeRow<LinearLightFn>;
        case BlendMode::ColorDodge:
            return &CompositeRow<ColorDodgeFn>;
        case BlendMode::ColorBurn:
            return &CompositeRow<ColorBurnFn>;
        default:
            return nullptr;
    }
}

} // namespace

bool HasFastModeRow(BlendMode mode) noexcept {
    return FastRowFor(mode) != nullptr || HasRecolorRow(mode);
}

void BlendModeRow(BlendMode mode, Color32* dst, const Color32* src, size_t count, float opacity) noexcept {
    if (opacity <= BlendMath::kZeroF) {
        return;
    }
    if (const FastRowFn fast_row = FastRowFor(mode)) {
        fast_row(mode, dst, src, count, opacity);
        return;
    }
    // Cor e Limiar terminam na mesclagem do Normal em linha, que só é igual a BlendMath::BlendNormal
    // pixel a pixel com opacidade até 1 (acima disso a linha do Normal copia a origem opaca).
    if (HasRecolorRow(mode) && opacity <= BlendMath::kUnitF) {
        BlendRecolorRow(mode, dst, src, count, opacity);
        return;
    }
    BlendModeRowReference(mode, dst, src, count, opacity);
}

#else

bool HasFastModeRow(BlendMode) noexcept {
    return false;
}

void BlendModeRow(BlendMode mode, Color32* dst, const Color32* src, size_t count, float opacity) noexcept {
    BlendModeRowReference(mode, dst, src, count, opacity);
}

#endif

} // namespace Draw
