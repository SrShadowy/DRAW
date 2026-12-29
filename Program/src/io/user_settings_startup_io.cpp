#include "user_settings_startup_io.hpp"
#include "state_crc32.hpp"
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. O CRC cobre os campos depois do magic/versão.
struct StartupChunkV1 {
    char magic[8]{};
    uint32_t version = kStartupChunkVersion;
    uint8_t open = static_cast<uint8_t>(kDefaultStartupOpenMode);
    uint8_t pad[3]{};
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<StartupChunkV1>);

constexpr size_t kCrcOffset = offsetof(StartupChunkV1, open);
constexpr size_t kCrcBytes = offsetof(StartupChunkV1, crc32) - kCrcOffset;

uint32_t ChunkCrc(const StartupChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

} // namespace

void UserSettingsStartupIO::Write(std::ostream& out, const StartupSettings& settings) {
    if (settings == StartupSettings{}) {
        return;
    }
    StartupChunkV1 chunk{};
    std::memcpy(chunk.magic, kStartupChunkMagic, sizeof(kStartupChunkMagic));
    chunk.open = static_cast<uint8_t>(settings.open);
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

size_t UserSettingsStartupIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(StartupChunkV1) ||
        std::memcmp(data, kStartupChunkMagic, sizeof(kStartupChunkMagic)) != 0) {
        return 0;
    }
    return sizeof(StartupChunkV1);
}

bool UserSettingsStartupIO::Read(const uint8_t* data, size_t size, StartupSettings& out) {
    if (ChunkBytes(data, size) == 0) {
        return false;
    }
    StartupChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (chunk.version != kStartupChunkVersion || chunk.crc32 != ChunkCrc(chunk) ||
        chunk.open >= kStartupOpenModeCount) {
        return false;
    }
    out.open = static_cast<StartupOpenMode>(chunk.open);
    return true;
}

} // namespace Draw
