#include "tile_pixel_convert.hpp"
#include <algorithm>
#include <cstring>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define DRAW_PIXEL_CONVERT_SSE2 1
#include <emmintrin.h>
#endif

namespace Draw {

void ConvertRowToPremultipliedARGB32Reference(const Color32* src, uint32_t* dst32, int32_t width) noexcept {
    for (int32_t x = 0; x < width; ++x) {
        const Color32 pixel = src[x];
        const uint32_t a = pixel.a;

        if (a == 255) {
            dst32[x] = (255u << 24) |
                       (static_cast<uint32_t>(pixel.r) << 16) |
                       (static_cast<uint32_t>(pixel.g) << 8) |
                       pixel.b;
        } else if (a == 0) {
            dst32[x] = 0;
        } else {
            const uint32_t tr = static_cast<uint32_t>(pixel.r) * a + 128u;
            const uint32_t tg = static_cast<uint32_t>(pixel.g) * a + 128u;
            const uint32_t tb = static_cast<uint32_t>(pixel.b) * a + 128u;
            const uint32_t pr = (tr + (tr >> 8)) >> 8;
            const uint32_t pg = (tg + (tg >> 8)) >> 8;
            const uint32_t pb = (tb + (tb >> 8)) >> 8;
            dst32[x] = (a << 24) | (pr << 16) | (pg << 8) | pb;
        }
    }
}

#if defined(DRAW_PIXEL_CONVERT_SSE2)

namespace {

constexpr int32_t kPixelsPerStep = 4;
constexpr int kDivideRoundBias = 128;   // o +128 da divisão por 255 com arredondamento
constexpr int kDivideShift = 8;
constexpr int kAlphaWordMask = 0xFFFF;
// Ordem das palavras dentro de um pixel: r, g, b, a (0 a 3).
constexpr int kAllAlpha = _MM_SHUFFLE(3, 3, 3, 3);       // a, a, a, a
constexpr int kSwapRedBlue = _MM_SHUFFLE(3, 0, 1, 2);    // b, g, r, a

// Dois pixels em palavras de 16 bits (r, g, b, a, r, g, b, a) → (b·a/255, g·a/255, r·a/255, a) ×2.
// É a conta geral da referência; os atalhos dela dão o mesmo valor: com a = 255,
// (c·255 + 128 + ((c·255 + 128) >> 8)) >> 8 == c, e com a = 0 tudo zera.
inline __m128i PremultiplyPair(__m128i words) noexcept {
    const __m128i alpha = _mm_shufflehi_epi16(_mm_shufflelo_epi16(words, kAllAlpha), kAllAlpha);
    const __m128i biased = _mm_add_epi16(_mm_mullo_epi16(words, alpha), _mm_set1_epi16(kDivideRoundBias));
    const __m128i scaled = _mm_srli_epi16(_mm_add_epi16(biased, _mm_srli_epi16(biased, kDivideShift)),
                                          kDivideShift);
    // A palavra do alfa fica com o alfa original, não com a·a/255.
    const __m128i alpha_word = _mm_set_epi16(static_cast<short>(kAlphaWordMask), 0, 0, 0,
                                             static_cast<short>(kAlphaWordMask), 0, 0, 0);
    const __m128i merged = _mm_or_si128(_mm_andnot_si128(alpha_word, scaled), _mm_and_si128(alpha_word, words));
    return _mm_shufflehi_epi16(_mm_shufflelo_epi16(merged, kSwapRedBlue), kSwapRedBlue);
}

} // namespace

void ConvertRowToPremultipliedARGB32(const Color32* src, uint32_t* dst32, int32_t width) noexcept {
    const __m128i zero = _mm_setzero_si128();
    int32_t x = 0;
    for (; x + kPixelsPerStep <= width; x += kPixelsPerStep) {
        const __m128i pixels = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + x));
        const __m128i low = PremultiplyPair(_mm_unpacklo_epi8(pixels, zero));
        const __m128i high = PremultiplyPair(_mm_unpackhi_epi8(pixels, zero));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst32 + x), _mm_packus_epi16(low, high));
    }
    ConvertRowToPremultipliedARGB32Reference(src + x, dst32 + x, width - x);
}

#else

void ConvertRowToPremultipliedARGB32(const Color32* src, uint32_t* dst32, int32_t width) noexcept {
    ConvertRowToPremultipliedARGB32Reference(src, dst32, width);
}

#endif

void ClearTileOutOfBounds(const Canvas& canvas,
                          const TileSurface& surface,
                          int32_t tile_x0,
                          int32_t tile_y0) {
    const int32_t canvas_w = canvas.Width();
    const int32_t canvas_h = canvas.Height();
    const int32_t valid_w = std::clamp(canvas_w - tile_x0, 0, Tile::SIZE);
    const int32_t valid_h = std::clamp(canvas_h - tile_y0, 0, Tile::SIZE);

    if (valid_w >= Tile::SIZE && valid_h >= Tile::SIZE) {
        return;
    }
    if (surface.data == nullptr) {
        return;
    }

    const int32_t bpl = surface.bytes_per_line;
    uint8_t* base = surface.data;
    constexpr size_t pixel_bytes = sizeof(Color32);

    for (int32_t y = valid_h; y < Tile::SIZE; ++y) {
        std::memset(base + static_cast<size_t>(y) * bpl, 0, Tile::SIZE * pixel_bytes);
    }
    for (int32_t y = 0; y < valid_h; ++y) {
        std::memset(base + static_cast<size_t>(y) * bpl + static_cast<size_t>(valid_w) * pixel_bytes,
                    0,
                    static_cast<size_t>(Tile::SIZE - valid_w) * pixel_bytes);
    }
}

void WriteTileSurfaceRegion(int32_t tx,
                            int32_t ty,
                            int32_t clip_x0,
                            int32_t clip_x1,
                            int32_t clip_y0,
                            int32_t clip_y1,
                            const Color32* accum,
                            const TileSurface& surface,
                            bool is_tile_local) {
    const int32_t tile_left = tx * Tile::SIZE;
    const int32_t tile_top = ty * Tile::SIZE;
    const int32_t width = clip_x1 - clip_x0;
    const int32_t height = clip_y1 - clip_y0;

    if (width <= 0 || height <= 0 || surface.data == nullptr) {
        return;
    }

    const bool is_argb_premul = surface.premultiplied;
    uint8_t* surface_data = surface.data;
    const int32_t bytes_per_line = surface.bytes_per_line;

    for (int32_t i = 0; i < height; ++i) {
        const int32_t canvas_y = clip_y0 + i;
        const int32_t src_row = canvas_y - tile_top;
        const int32_t src_col = clip_x0 - tile_left;
        const Color32* src = accum + static_cast<size_t>(src_row) * Tile::SIZE + src_col;
        const int32_t dy = is_tile_local ? src_row : canvas_y;
        const int32_t dx = is_tile_local ? src_col : clip_x0;
        uint8_t* dst_row = surface_data + static_cast<size_t>(dy) * bytes_per_line;

        if (is_argb_premul) {
            uint32_t* dst32 = reinterpret_cast<uint32_t*>(dst_row) + static_cast<size_t>(dx);
            ConvertRowToPremultipliedARGB32(src, dst32, width);
        } else {
            Color32* dst_c32 = reinterpret_cast<Color32*>(dst_row) + static_cast<size_t>(dx);
            std::memcpy(dst_c32, src, static_cast<size_t>(width) * sizeof(Color32));
        }
    }
}

} // namespace Draw
