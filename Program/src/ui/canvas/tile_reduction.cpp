#include "tile_reduction.hpp"
#include "../../core/base/thread_scratch.hpp"

#include <cstddef>
#include <vector>

#if defined(__SSE2__) || defined(_M_X64)
#define DRAW_TILE_REDUCTION_SSE2 1
#include <emmintrin.h>
#endif

namespace Draw {

namespace {

constexpr double kHalf = 0.5;
constexpr uint32_t kChannelMask = 0xFF;
constexpr int kChannelBits = 8;
constexpr int kPixelBits = 32;
constexpr uint32_t kRounding = 2;   // metade de 4, os pixels de cada média
constexpr int kAverageShift = 2;    // dividir por 4

uint32_t AverageOf(uint32_t a, uint32_t b, uint32_t c, uint32_t d) noexcept {
    uint32_t out = 0;
    for (int shift = 0; shift < kPixelBits; shift += kChannelBits) {
        const uint32_t sum = ((a >> shift) & kChannelMask) + ((b >> shift) & kChannelMask) +
                             ((c >> shift) & kChannelMask) + ((d >> shift) & kChannelMask);
        out |= ((sum + kRounding) >> kAverageShift) << shift;
    }
    return out;
}

// Pode escrever por cima da própria origem: cada saída fica antes do que ainda falta ler.
void HalveInto(const uint32_t* in, int side, uint32_t* out) noexcept {
    const int half = side / 2;
    for (int y = 0; y < half; ++y) {
        const uint32_t* top = in + static_cast<ptrdiff_t>(2 * y) * side;
        const uint32_t* bottom = top + side;
        uint32_t* row = out + static_cast<ptrdiff_t>(y) * half;
        int x = 0;
#if defined(DRAW_TILE_REDUCTION_SSE2)
        const __m128i zero = _mm_setzero_si128();
        const __m128i rounding = _mm_set1_epi16(static_cast<short>(kRounding));
        for (; x + 2 <= half; x += 2) {   // 4×2 pixels de entrada, 2 de saída
            const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(top + 2 * x));
            const __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(bottom + 2 * x));
            const __m128i lo = _mm_add_epi16(_mm_unpacklo_epi8(a, zero), _mm_unpacklo_epi8(b, zero));
            const __m128i hi = _mm_add_epi16(_mm_unpackhi_epi8(a, zero), _mm_unpackhi_epi8(b, zero));
            const __m128i sum = _mm_add_epi16(_mm_unpacklo_epi64(lo, hi), _mm_unpackhi_epi64(lo, hi));
            const __m128i mean = _mm_srli_epi16(_mm_add_epi16(sum, rounding), kAverageShift);
            _mm_storel_epi64(reinterpret_cast<__m128i*>(row + x), _mm_packus_epi16(mean, mean));
        }
#endif
        for (; x < half; ++x) {
            row[x] = AverageOf(top[2 * x], top[2 * x + 1], bottom[2 * x], bottom[2 * x + 1]);
        }
    }
}

} // namespace

int TileReductionForScale(double scale) noexcept {
    int reduction = 0;
    for (double limit = kHalf; reduction < kMaxTileReduction && scale <= limit; limit *= kHalf) {
        ++reduction;
    }
    return reduction;
}

void ReduceTile(const uint32_t* pixels, int side, int reduction, uint32_t* out) {
    if (reduction == 1) {
        HalveInto(pixels, side, out);
        return;
    }
    static ThreadScratch<std::vector<uint32_t>> scratch;
    std::vector<uint32_t>& work = scratch.Get();
    int current = side / 2;
    work.resize(static_cast<size_t>(current) * current);
    HalveInto(pixels, side, work.data());
    for (int step = 2; step < reduction; ++step) {
        HalveInto(work.data(), current, work.data());
        current /= 2;
    }
    HalveInto(work.data(), current, out);
}

} // namespace Draw
