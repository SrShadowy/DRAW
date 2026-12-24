#include "blend_row_source.hpp"
#include "../core/effects/blend_modes.hpp"
#include "../core/layers/layer.hpp"

#include <algorithm>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define DRAW_BLEND_SOURCE_SSE2 1
#include <emmintrin.h>
#endif

namespace Draw {

namespace {

constexpr uint32_t kOpaqueAlpha = 255;

// Alfa da camada multiplicado por um fator de 0 a 255 (a base do recorte, ou o que a máscara deixa
// à mostra), em inteiros.
inline uint8_t ScaleAlpha(uint8_t alpha, uint8_t factor) noexcept {
    return static_cast<uint8_t>((static_cast<uint32_t>(alpha) * factor) / kOpaqueAlpha);
}

void ScaleRowAlphaReference(Color32* row, const Color32* factors, size_t count) noexcept {
    for (size_t i = 0; i < count; ++i) {
        row[i].a = ScaleAlpha(row[i].a, factors[i].a);
    }
}

// F25: a máscara de camada guarda QUANTO ESCONDE (0 = nada, 255 = tudo), então ladrilho ausente e
// ladrilho zerado dizem a mesma coisa: tudo visível. O alfa da camada é multiplicado pelo que sobra.
void HideRowAlphaReference(Color32* row, const Color32* hidden, size_t count) noexcept {
    for (size_t i = 0; i < count; ++i) {
        row[i].a = ScaleAlpha(row[i].a, static_cast<uint8_t>(kOpaqueAlpha - hidden[i].a));
    }
}

void ApplyRowLayerColor(const TileRef& ref, const Color32* src, size_t count, Color32* out) noexcept {
    for (size_t i = 0; i < count; ++i) {
        out[i] = ApplyLayerColor(src[i], ref.layer_color, ref.sub_color);
    }
}

#if defined(DRAW_BLEND_SOURCE_SSE2)

constexpr size_t kPixelsPerStep = 4;
constexpr int kAlphaShift = 24;
constexpr int kColorMask = 0x00FFFFFF;
// x / 255 exato para 0 <= x <= 65535: (x * 0x8081) >> 23, feito como a metade alta de 16 bits (>> 16)
// e mais 7.
constexpr short kDiv255Multiplier = static_cast<short>(0x8081);
constexpr int kDiv255ExtraShift = 7;

void ScaleRowAlpha(Color32* row, const Color32* factors, size_t count) noexcept {
    const __m128i color_mask = _mm_set1_epi32(kColorMask);
    const __m128i div255 = _mm_set1_epi16(kDiv255Multiplier);
    size_t i = 0;
    for (; i + kPixelsPerStep <= count; i += kPixelsPerStep) {
        __m128i* pixels = reinterpret_cast<__m128i*>(row + i);
        const __m128i p = _mm_loadu_si128(pixels);
        const __m128i f = _mm_loadu_si128(reinterpret_cast<const __m128i*>(factors + i));
        // Cada pista de 32 bits guarda o alfa (0..255) na palavra baixa: o produto cabe em 16 bits.
        const __m128i product = _mm_mullo_epi16(_mm_srli_epi32(p, kAlphaShift), _mm_srli_epi32(f, kAlphaShift));
        const __m128i scaled = _mm_srli_epi16(_mm_mulhi_epu16(product, div255), kDiv255ExtraShift);
        const __m128i color = _mm_and_si128(p, color_mask);
        _mm_storeu_si128(pixels, _mm_or_si128(color, _mm_slli_epi32(scaled, kAlphaShift)));
    }
    ScaleRowAlphaReference(row + i, factors + i, count - i);
}

// Como ScaleRowAlpha, com o fator 255 - alfa da máscara (F25).
void HideRowAlpha(Color32* row, const Color32* hidden, size_t count) noexcept {
    const __m128i color_mask = _mm_set1_epi32(kColorMask);
    const __m128i div255 = _mm_set1_epi16(kDiv255Multiplier);
    const __m128i opaque = _mm_set1_epi32(static_cast<int>(kOpaqueAlpha));
    size_t i = 0;
    for (; i + kPixelsPerStep <= count; i += kPixelsPerStep) {
        __m128i* pixels = reinterpret_cast<__m128i*>(row + i);
        const __m128i p = _mm_loadu_si128(pixels);
        const __m128i h = _mm_loadu_si128(reinterpret_cast<const __m128i*>(hidden + i));
        const __m128i shown = _mm_sub_epi32(opaque, _mm_srli_epi32(h, kAlphaShift));
        const __m128i product = _mm_mullo_epi16(_mm_srli_epi32(p, kAlphaShift), shown);
        const __m128i scaled = _mm_srli_epi16(_mm_mulhi_epu16(product, div255), kDiv255ExtraShift);
        const __m128i color = _mm_and_si128(p, color_mask);
        _mm_storeu_si128(pixels, _mm_or_si128(color, _mm_slli_epi32(scaled, kAlphaShift)));
    }
    HideRowAlphaReference(row + i, hidden + i, count - i);
}

#else

void ScaleRowAlpha(Color32* row, const Color32* factors, size_t count) noexcept {
    ScaleRowAlphaReference(row, factors, count);
}

void HideRowAlpha(Color32* row, const Color32* hidden, size_t count) noexcept {
    HideRowAlphaReference(row, hidden, count);
}

#endif

using ScaleRowFn = void (*)(Color32*, const Color32*, size_t) noexcept;

void PrepareWith(const TileRef& ref, size_t row_offset, size_t count, Color32* out, ScaleRowFn scale,
                 ScaleRowFn hide) noexcept {
    const Color32* src = ref.pixels + row_offset;
    if (ref.has_layer_color) {
        ApplyRowLayerColor(ref, src, count, out);
    } else {
        std::copy_n(src, count, out);
    }
    if (ref.mask_pixels) {
        hide(out, ref.mask_pixels + row_offset, count);
    }
    if (ref.folder_masks) {
        for (const Color32* mask : *ref.folder_masks) {
            hide(out, mask + row_offset, count);
        }
    }
    if (ref.clip_pixels) {
        scale(out, ref.clip_pixels + row_offset, count);
    }
}

} // namespace

void PrepareLayerRowReference(const TileRef& ref, size_t row_offset, size_t count, Color32* out) noexcept {
    PrepareWith(ref, row_offset, count, out, &ScaleRowAlphaReference, &HideRowAlphaReference);
}

void PrepareLayerRow(const TileRef& ref, size_t row_offset, size_t count, Color32* out) noexcept {
    PrepareWith(ref, row_offset, count, out, &ScaleRowAlpha, &HideRowAlpha);
}

void BlendLayerRowReference(const TileRef& ref, Color32* accum, size_t row_offset, size_t first,
                            size_t count) noexcept {
    row_offset += first;
    const Color32* src = ref.pixels + row_offset;
    Color32* dst = accum + row_offset;
    for (size_t i = 0; i < count; ++i) {
        Color32 s = src[i];
        if (s.a == 0) {
            continue;
        }
        if (ref.has_layer_color) {
            s = ApplyLayerColor(s, ref.layer_color, ref.sub_color);
        }
        if (ref.mask_pixels) {
            s.a = ScaleAlpha(s.a, static_cast<uint8_t>(kOpaqueAlpha - ref.mask_pixels[row_offset + i].a));
            if (s.a == 0) {
                continue;
            }
        }
        if (ref.folder_masks) {
            for (const Color32* mask : *ref.folder_masks) {
                s.a = ScaleAlpha(s.a, static_cast<uint8_t>(kOpaqueAlpha - mask[row_offset + i].a));
            }
            if (s.a == 0) {
                continue;
            }
        }
        if (ref.clip_pixels) {
            s.a = ScaleAlpha(s.a, ref.clip_pixels[row_offset + i].a);
            if (s.a == 0) {
                continue;
            }
        }
        dst[i] = BlendMath::BlendAt(dst[i], s, ref.mode, ref.opacity, static_cast<uint32_t>(row_offset + i));
    }
}

} // namespace Draw
