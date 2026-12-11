#include "user_settings_update_io.hpp"
#include "state_crc32.hpp"
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. O CRC cobre os campos depois do magic/versão.
struct UpdateChunkV1 {
    char magic[8]{};
    uint32_t version = kUpdateChunkVersion;
    uint8_t check_on_startup = kDefaultCheckUpdatesOnStartup;
    uint8_t pad[3]{};
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<UpdateChunkV1>);

constexpr size_t kCrcOffset = offsetof(UpdateChunkV1, check_on_startup);
constexpr size_t kCrcBytes = offsetof(UpdateChunkV1, crc32) - kCrcOffset;

uint32_t ChunkCrc(const UpdateChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

} // namespace

void UserSettingsUpdateIO::Write(std::ostream& out, const UpdateSettings& settings) {
    if (settings == UpdateSettings{}) {
        return;
    }
    UpdateChunkV1 chunk{};
    std::memcpy(chunk.magic, kUpdateChunkMagic, sizeof(kUpdateChunkMagic));
    chunk.check_on_startup = settings.check_on_startup ? 1 : 0;
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

size_t UserSettingsUpdateIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(UpdateChunkV1) ||
        std::memcmp(data, kUpdateChunkMagic, sizeof(kUpdateChunkMagic)) != 0) {
        return 0;
    }
    return sizeof(UpdateChunkV1);
}

bool UserSettingsUpdateIO::Read(const uint8_t* data, size_t size, UpdateSettings& out) {
    if (!data || size < sizeof(UpdateChunkV1)) {
        return false;
    }
    UpdateChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, kUpdateChunkMagic, sizeof(kUpdateChunkMagic)) != 0) {
        return false;
    }
    if (chunk.version != kUpdateChunkVersion || chunk.crc32 != ChunkCrc(chunk) ||
        chunk.check_on_startup > 1) {
        return false;
    }
    UpdateSettings settings;
    settings.check_on_startup = (chunk.check_on_startup != 0);
    out = settings;
    return true;
}

} // namespace Draw
