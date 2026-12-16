#include "user_settings_bucket_io.hpp"
#include "state_crc32.hpp"
#include <algorithm>
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. O CRC cobre os campos depois do magic/versão. `source` (F23c), `gap_close` (F23d) e
// `gesture` (F23e) ocupam bytes que antes iam zerados: arquivo sem eles lê como "camada atual", "sem
// fechar vãos" e "clique". "Fechar formas abertas" do laço vai no bit alto do byte do gesto (os gestos
// cabem nos bits de baixo): um build anterior lê o gesto com esse bit como fora da faixa e volta ao
// clique, sem ler nada errado nos outros campos.
struct BucketChunkV1 {
    char magic[8]{};
    uint32_t version = kBucketChunkVersion;
    int32_t tolerance = kDefaultBucketTolerance;
    int32_t expand_px = 0;
    uint8_t antialias = 0;
    uint8_t source = 0;
    uint8_t gap_close = 0;
    uint8_t gesture = 0;
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<BucketChunkV1>);

constexpr uint8_t kLassoCloseGapsBit = 0x80;

constexpr size_t kBucketCrcOffset = offsetof(BucketChunkV1, tolerance);
constexpr size_t kBucketCrcBytes = offsetof(BucketChunkV1, crc32) - kBucketCrcOffset;

uint32_t ChunkCrc(const BucketChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kBucketCrcOffset, kBucketCrcBytes);
}

} // namespace

void UserSettingsBucketIO::Sanitize(BucketSettings& settings) noexcept {
    settings.tolerance = std::clamp(settings.tolerance, 0, kMaxBucketTolerance);
    settings.expand_px = std::clamp(settings.expand_px, -kMaxBucketExpandPx, kMaxBucketExpandPx);
    settings.gap_close_px = std::clamp(settings.gap_close_px, 0, kMaxBucketGapPx);
    if (static_cast<uint8_t>(settings.gesture) > kMaxBucketGesture) {
        settings.gesture = BucketGesture::Click;
    }
    if (static_cast<uint8_t>(settings.source) > kMaxBucketSource) {
        settings.source = BucketSource::CurrentLayer;
    }
}

void UserSettingsBucketIO::Write(std::ostream& out, const BucketSettings& settings, const ChunkMagic& magic,
                                 const BucketSettings& baseline) {
    if (settings == baseline) {
        return;
    }
    BucketChunkV1 chunk{};
    std::memcpy(chunk.magic, magic, sizeof(ChunkMagic));
    chunk.tolerance = settings.tolerance;
    chunk.expand_px = settings.expand_px;
    chunk.antialias = settings.antialias ? 1 : 0;
    chunk.source = static_cast<uint8_t>(settings.source);
    chunk.gap_close = static_cast<uint8_t>(settings.gap_close_px);
    chunk.gesture = static_cast<uint8_t>(static_cast<uint8_t>(settings.gesture) |
                                         (settings.lasso_close_gaps ? kLassoCloseGapsBit : 0));
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

size_t UserSettingsBucketIO::ChunkBytes(const uint8_t* data, size_t size, const ChunkMagic& magic) noexcept {
    if (!data || size < sizeof(BucketChunkV1) || std::memcmp(data, magic, sizeof(ChunkMagic)) != 0) {
        return 0;
    }
    return sizeof(BucketChunkV1);
}

bool UserSettingsBucketIO::Read(const uint8_t* data, size_t size, BucketSettings& out, const ChunkMagic& magic) {
    if (!data || size < sizeof(BucketChunkV1)) {
        return false;
    }
    BucketChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, magic, sizeof(ChunkMagic)) != 0) {
        return false;
    }
    if (chunk.version != kBucketChunkVersion || chunk.crc32 != ChunkCrc(chunk)) {
        return false;
    }
    BucketSettings settings;
    settings.tolerance = chunk.tolerance;
    settings.expand_px = chunk.expand_px;
    settings.antialias = (chunk.antialias != 0);
    settings.source = static_cast<BucketSource>(chunk.source);
    settings.gap_close_px = chunk.gap_close;
    settings.gesture = static_cast<BucketGesture>(chunk.gesture & ~kLassoCloseGapsBit);
    settings.lasso_close_gaps = (chunk.gesture & kLassoCloseGapsBit) != 0;
    Sanitize(settings);
    out = settings;
    return true;
}

} // namespace Draw
