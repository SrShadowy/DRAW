#include "blend_row_separable.hpp"
#include "blend_row_composite.hpp"
#include "blend_row_recolor.hpp"
#include "../core/effects/blend_modes.hpp"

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
            // Os outros: a escolha fica com BlendMath::Blend.
            BlendEachPixel(dst, src, count, opacity,
                           [mode](C d, C s, float o) { return BlendMath::Blend(d, s, mode, o); });
            return;
    }
}

#if defined(DRAW_BLEND_SEPARABLE_SSE2)

namespace {

using namespace BlendRowSse2;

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

struct ColorBurnFn {
    static __m128i Mix(__m128i d, __m128i s) noexcept {
        const __m128i max_channel = _mm_set1_epi32(kChannelMax);
        const __m128i burned = Invert(DivideClamped(_mm_mullo_epi16(Invert(d), max_channel), s));
        return _mm_andnot_si128(_mm_cmpeq_epi32(s, _mm_setzero_si128()), burned);
    }
};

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
            return ContrastRowFor(mode);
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
