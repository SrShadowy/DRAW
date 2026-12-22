#include "user_settings_gpu_io.hpp"
#include "state_crc32.hpp"
#include <algorithm>
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. O CRC cobre os campos depois do magic/versão.
struct GpuDeviceChunkV1 {
    char magic[8]{};
    uint32_t version = kGpuDeviceChunkVersion;
    char device_id[kGpuDeviceIdBytes]{};
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<GpuDeviceChunkV1>);

constexpr size_t kCrcOffset = offsetof(GpuDeviceChunkV1, device_id);
constexpr size_t kCrcBytes = offsetof(GpuDeviceChunkV1, crc32) - kCrcOffset;

uint32_t ChunkCrc(const GpuDeviceChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

} // namespace

void UserSettingsGpuIO::Write(std::ostream& out, const GpuDeviceSettings& settings) {
    if (settings == GpuDeviceSettings{}) {
        return;
    }
    GpuDeviceChunkV1 chunk{};
    std::memcpy(chunk.magic, kGpuDeviceChunkMagic, sizeof(kGpuDeviceChunkMagic));
    const size_t length = std::min(settings.device_id.size(), kGpuDeviceIdBytes - 1);
    std::memcpy(chunk.device_id, settings.device_id.data(), length);
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

size_t UserSettingsGpuIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(GpuDeviceChunkV1) ||
        std::memcmp(data, kGpuDeviceChunkMagic, sizeof(kGpuDeviceChunkMagic)) != 0) {
        return 0;
    }
    return sizeof(GpuDeviceChunkV1);
}

bool UserSettingsGpuIO::Read(const uint8_t* data, size_t size, GpuDeviceSettings& out) {
    if (!data || size < sizeof(GpuDeviceChunkV1)) {
        return false;
    }
    GpuDeviceChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, kGpuDeviceChunkMagic, sizeof(kGpuDeviceChunkMagic)) != 0) {
        return false;
    }
    // O identificador tem de terminar dentro do campo.
    if (chunk.version != kGpuDeviceChunkVersion || chunk.crc32 != ChunkCrc(chunk) ||
        chunk.device_id[kGpuDeviceIdBytes - 1] != 0) {
        return false;
    }
    GpuDeviceSettings settings;
    settings.device_id = chunk.device_id;
    out = settings;
    return true;
}

} // namespace Draw
