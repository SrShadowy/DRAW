#include "user_settings_shape_io.hpp"
#include "state_crc32.hpp"
#include <algorithm>
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. O CRC cobre os campos depois do magic/versão.
struct AutoShapeChunkV1 {
    char magic[8]{};
    uint32_t version = kAutoShapeChunkVersion;
    uint8_t enabled = 0;
    uint8_t pad[3]{};
    int32_t hold_ms = kDefaultAutoShapeHoldMs;
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<AutoShapeChunkV1>);

constexpr size_t kCrcOffset = offsetof(AutoShapeChunkV1, enabled);
constexpr size_t kCrcBytes = offsetof(AutoShapeChunkV1, crc32) - kCrcOffset;

uint32_t ChunkCrc(const AutoShapeChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

} // namespace

void UserSettingsShapeIO::Sanitize(AutoShapeSettings& settings) noexcept {
    settings.hold_ms = std::clamp(settings.hold_ms, kMinAutoShapeHoldMs, kMaxAutoShapeHoldMs);
}

void UserSettingsShapeIO::Write(std::ostream& out, const AutoShapeSettings& settings) {
    if (settings == AutoShapeSettings{}) {
        return;
    }
    AutoShapeChunkV1 chunk{};
    std::memcpy(chunk.magic, kAutoShapeChunkMagic, sizeof(kAutoShapeChunkMagic));
    chunk.enabled = settings.enabled ? 1 : 0;
    chunk.hold_ms = settings.hold_ms;
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

size_t UserSettingsShapeIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(AutoShapeChunkV1) ||
        std::memcmp(data, kAutoShapeChunkMagic, sizeof(kAutoShapeChunkMagic)) != 0) {
        return 0;
    }
    return sizeof(AutoShapeChunkV1);
}

bool UserSettingsShapeIO::Read(const uint8_t* data, size_t size, AutoShapeSettings& out) {
    if (!data || size < sizeof(AutoShapeChunkV1)) {
        return false;
    }
    AutoShapeChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, kAutoShapeChunkMagic, sizeof(kAutoShapeChunkMagic)) != 0) {
        return false;
    }
    if (chunk.version != kAutoShapeChunkVersion || chunk.crc32 != ChunkCrc(chunk) || chunk.enabled > 1) {
        return false;
    }
    AutoShapeSettings settings;
    settings.enabled = (chunk.enabled != 0);
    settings.hold_ms = chunk.hold_ms;
    Sanitize(settings);
    out = settings;
    return true;
}

} // namespace Draw
