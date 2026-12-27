#include "tile.hpp"
#include "../base/memory_reserve.hpp"
#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <new>
#include <vector>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define DRAW_TILE_SCAN_SSE2 1
#include <emmintrin.h>
#endif

namespace Draw {

namespace {

// Primeiro pixel com alfa em [first, last), ou `last` se não houver. Varredura de referência: dois
// pixels vizinhos por palavra de 64 bits.
size_t FindAlphaPixelReference(const Color32* pixels, size_t first, size_t last) noexcept {
    constexpr uint64_t kAlphaMask64 = 0xFF000000FF000000ULL;
    constexpr size_t kPixelsPerWord = 2;
    const auto* words = reinterpret_cast<const uint64_t*>(pixels);
    for (size_t i = first; i < last; i += kPixelsPerWord) {
        if ((words[i / kPixelsPerWord] & kAlphaMask64) != 0) {
            return (pixels[i].a != 0) ? i : i + 1;
        }
    }
    return last;
}

#if defined(DRAW_TILE_SCAN_SSE2)

// O mesmo, 16 pixels (64 bytes, uma linha de cache) por passo: junta os 4 registradores com OU e
// olha o alfa uma vez. É o que conta no ladrilho alocado e todo transparente, que não tem pixel de
// dica e é lido inteiro a cada consulta. O bloco com alfa é resolvido pela referência.
size_t FindAlphaPixel(const Color32* pixels) noexcept {
    constexpr size_t kPixelsPerBlock = 16;
    constexpr int kAlphaMask32 = static_cast<int>(0xFF000000u);
    constexpr int kAllBytesEqual = 0xFFFF;
    static_assert(Tile::PIXEL_COUNT % kPixelsPerBlock == 0);
    const __m128i alpha_mask = _mm_set1_epi32(kAlphaMask32);
    const __m128i zero = _mm_setzero_si128();
    for (size_t i = 0; i < Tile::PIXEL_COUNT; i += kPixelsPerBlock) {
        const auto* block = reinterpret_cast<const __m128i*>(pixels + i);
        const __m128i low = _mm_or_si128(_mm_loadu_si128(block), _mm_loadu_si128(block + 1));
        const __m128i high = _mm_or_si128(_mm_loadu_si128(block + 2), _mm_loadu_si128(block + 3));
        const __m128i alpha = _mm_and_si128(_mm_or_si128(low, high), alpha_mask);
        if (_mm_movemask_epi8(_mm_cmpeq_epi8(alpha, zero)) != kAllBytesEqual) {
            return FindAlphaPixelReference(pixels, i, i + kPixelsPerBlock);
        }
    }
    return Tile::PIXEL_COUNT;
}

#else

size_t FindAlphaPixel(const Color32* pixels) noexcept {
    return FindAlphaPixelReference(pixels, 0, Tile::PIXEL_COUNT);
}

#endif

Color32* AllocRawTileBuffer() noexcept {
#if defined(_WIN32)
    return static_cast<Color32*>(_aligned_malloc(Tile::BYTE_SIZE, Tile::ALIGNMENT_BYTES));
#else
    return static_cast<Color32*>(std::aligned_alloc(Tile::ALIGNMENT_BYTES, Tile::BYTE_SIZE));
#endif
}

void FreeRawTileBuffer(Color32* ptr) noexcept {
    if (!ptr) {
        return;
    }
#if defined(_WIN32)
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
}

struct TileBufferPool {
    std::mutex mutex;
    std::vector<Color32*> buffers;
    size_t limit = Tile::MAX_POOLED_BUFFERS;
};

// Nunca destruído: ladrilhos guardados em estáticas (a camada copiada, por exemplo) são devolvidos
// ao fim do processo, depois das estáticas locais. O sistema recolhe a memória.
TileBufferPool& GlobalTileBufferPool() noexcept {
    static TileBufferPool& pool = *new TileBufferPool;
    return pool;
}

// Sem memória, lança: quem recebesse um ladrilho sem pixels escreveria no endereço zero.
Color32* AcquireTileBuffer() {
    TileBufferPool& pool = GlobalTileBufferPool();
    {
        std::lock_guard<std::mutex> lock(pool.mutex);
        if (!pool.buffers.empty()) {
            Color32* ptr = pool.buffers.back();
            pool.buffers.pop_back();
            return ptr;
        }
    }
    Color32* fresh = AllocRawTileBuffer();
    while (!fresh) {
        if (!MemoryReserve::Release()) {
            throw std::bad_alloc();
        }
        fresh = AllocRawTileBuffer();
    }
    return fresh;
}

void ReleaseTileBuffer(Color32* ptr) noexcept {
    if (!ptr) {
        return;
    }
    TileBufferPool& pool = GlobalTileBufferPool();
    {
        std::lock_guard<std::mutex> lock(pool.mutex);
        if (pool.buffers.size() < pool.limit) {
            pool.buffers.push_back(ptr);
            return;
        }
    }
    FreeRawTileBuffer(ptr);
}

} // namespace

void Tile::ReleasePooledBuffers() noexcept {
    TileBufferPool& pool = GlobalTileBufferPool();
    std::vector<Color32*> to_free;
    {
        std::lock_guard<std::mutex> lock(pool.mutex);
        to_free.swap(pool.buffers);
    }
    for (Color32* ptr : to_free) {
        FreeRawTileBuffer(ptr);
    }
}

void Tile::SetPooledBufferLimit(size_t limit) noexcept {
    TileBufferPool& pool = GlobalTileBufferPool();
    std::lock_guard<std::mutex> lock(pool.mutex);
    pool.limit = std::min(limit, MAX_GESTURE_POOLED_BUFFERS);
}

Tile::Tile() {
    pixels_ = AcquireTileBuffer();
    std::memset(static_cast<void*>(pixels_), 0, BYTE_SIZE);
}

Tile::Tile(Uninitialized) : pixels_(AcquireTileBuffer()) {}

Tile::~Tile() noexcept {
    if (pixels_) {
        ReleaseTileBuffer(pixels_);
        pixels_ = nullptr;
    }
}

Tile::Tile(Tile&& other) noexcept 
    : pixels_(other.pixels_), is_dirty_(other.is_dirty_), revision_(other.revision_),
      opaque_pixel_hint_(other.opaque_pixel_hint_.load(std::memory_order_relaxed)) {
    other.pixels_ = nullptr;
    other.is_dirty_ = false;
}

Tile& Tile::operator=(Tile&& other) noexcept {
    if (this != &other) {
        if (pixels_) {
            ReleaseTileBuffer(pixels_);
        }
        pixels_ = other.pixels_;
        is_dirty_ = other.is_dirty_;
        revision_ = other.revision_;
        CopyOpaquePixelHint(other);
        other.pixels_ = nullptr;
        other.is_dirty_ = false;
    }
    return *this;
}

Tile::Tile(const Tile& other) {
    pixels_ = AcquireTileBuffer();
    if (pixels_ && other.pixels_) {
        std::memcpy(static_cast<void*>(pixels_), other.pixels_, BYTE_SIZE);
    }
    is_dirty_ = other.is_dirty_;
    revision_ = other.revision_;
    CopyOpaquePixelHint(other);
}

Tile& Tile::operator=(const Tile& other) {
    if (this != &other) {
        if (!pixels_) {
            pixels_ = AcquireTileBuffer();
        }
        if (pixels_ && other.pixels_) {
            std::memcpy(static_cast<void*>(pixels_), other.pixels_, BYTE_SIZE);
        }
        is_dirty_ = other.is_dirty_;
        revision_ = other.revision_;
        CopyOpaquePixelHint(other);
    }
    return *this;
}

void Tile::Clear(Color32 color) noexcept {
    if (!pixels_) {
        return;
    }
    if (color == Color32::Transparent()) {
        std::memset(static_cast<void*>(pixels_), 0, BYTE_SIZE);
    } else {
        uint32_t val = *reinterpret_cast<const uint32_t*>(&color);
        uint32_t* p = reinterpret_cast<uint32_t*>(pixels_);
        for (size_t i = 0; i < PIXEL_COUNT; ++i) {
            p[i] = val;
        }
    }
    is_dirty_ = true;
    revision_++;
}

bool Tile::IsCompletelyTransparent() const noexcept {
    if (!pixels_) {
        return true;
    }
    // O pixel que tinha alfa na última varredura quase sempre ainda tem: responde sem varrer.
    if (pixels_[opaque_pixel_hint_.load(std::memory_order_relaxed)].a != 0) {
        return false;
    }
    const size_t alpha_pixel = FindAlphaPixel(pixels_);
    if (alpha_pixel == PIXEL_COUNT) {
        return true;
    }
    opaque_pixel_hint_.store(static_cast<uint32_t>(alpha_pixel), std::memory_order_relaxed);
    return false;
}

void Tile::CopyOpaquePixelHint(const Tile& other) noexcept {
    opaque_pixel_hint_.store(other.opaque_pixel_hint_.load(std::memory_order_relaxed),
                             std::memory_order_relaxed);
}

} // namespace Draw
