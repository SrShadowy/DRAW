#include "user_settings_linework_io.hpp"
#include "state_crc32.hpp"
#include <algorithm>
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. O CRC cobre os campos depois do magic/versão.
struct EraserChunkV1 {
    char magic[8]{};
    uint32_t version = kLineworkEraserChunkVersion;
    uint8_t mode = 0;
    uint8_t pad[3]{};
    int32_t size_px = kLineworkDefaultEraserSizePx;
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<EraserChunkV1>);

constexpr size_t kCrcOffset = offsetof(EraserChunkV1, mode);
constexpr size_t kCrcBytes = offsetof(EraserChunkV1, crc32) - kCrcOffset;

uint32_t ChunkCrc(const EraserChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

} // namespace

void UserSettingsLineworkIO::Sanitize(LineworkEraserSettings& settings) noexcept {
    settings.size_px = std::clamp(settings.size_px, kLineworkMinEraserSizePx, kLineworkMaxEraserSizePx);
    if (static_cast<uint8_t>(settings.mode) >= kLineworkEraserModeCount) {
        settings.mode = LineworkEraserMode::WholeStroke;
    }
}

void UserSettingsLineworkIO::Write(std::ostream& out, const LineworkEraserSettings& settings) {
    if (settings == LineworkEraserSettings{}) {
        return;
    }
    EraserChunkV1 chunk{};
    std::memcpy(chunk.magic, kLineworkEraserChunkMagic, sizeof(kLineworkEraserChunkMagic));
    chunk.mode = static_cast<uint8_t>(settings.mode);
    chunk.size_px = settings.size_px;
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

size_t UserSettingsLineworkIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(EraserChunkV1) ||
        std::memcmp(data, kLineworkEraserChunkMagic, sizeof(kLineworkEraserChunkMagic)) != 0) {
        return 0;
    }
    return sizeof(EraserChunkV1);
}

bool UserSettingsLineworkIO::Read(const uint8_t* data, size_t size, LineworkEraserSettings& out) {
    if (ChunkBytes(data, size) == 0) {
        return false;
    }
    EraserChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (chunk.version != kLineworkEraserChunkVersion || chunk.crc32 != ChunkCrc(chunk) ||
        chunk.mode >= kLineworkEraserModeCount) {
        return false;
    }
    LineworkEraserSettings settings{static_cast<LineworkEraserMode>(chunk.mode), chunk.size_px};
    Sanitize(settings);
    out = settings;
    return true;
}

} // namespace Draw
