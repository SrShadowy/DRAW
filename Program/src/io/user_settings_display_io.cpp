#include "user_settings_display_io.hpp"
#include "state_crc32.hpp"
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. O CRC cobre os campos depois do magic/versão.
struct DisplayChunkV1 {
    char magic[8]{};
    uint32_t version = kDisplayChunkVersion;
    uint8_t gpu_view = kDefaultGpuView;
    uint8_t gpu_stamp = kDefaultGpuStamp;
    uint8_t mask_tint_hidden = 0;   // era folga (0): arquivo antigo = vermelho à mostra
    uint8_t brush_preview_hidden = 0;   // era folga (0): arquivo antigo = prévia à mostra
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<DisplayChunkV1>);

constexpr size_t kCrcOffset = offsetof(DisplayChunkV1, gpu_view);
constexpr size_t kCrcBytes = offsetof(DisplayChunkV1, crc32) - kCrcOffset;

uint32_t ChunkCrc(const DisplayChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

} // namespace

void UserSettingsDisplayIO::Write(std::ostream& out, const DisplaySettings& settings) {
    if (settings == DisplaySettings{}) {
        return;
    }
    DisplayChunkV1 chunk{};
    std::memcpy(chunk.magic, kDisplayChunkMagic, sizeof(kDisplayChunkMagic));
    chunk.gpu_view = settings.gpu_view ? 1 : 0;
    chunk.gpu_stamp = settings.gpu_stamp ? 1 : 0;
    chunk.mask_tint_hidden = settings.mask_tint ? 0 : 1;
    chunk.brush_preview_hidden = settings.brush_preview ? 0 : 1;
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

size_t UserSettingsDisplayIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(DisplayChunkV1) ||
        std::memcmp(data, kDisplayChunkMagic, sizeof(kDisplayChunkMagic)) != 0) {
        return 0;
    }
    return sizeof(DisplayChunkV1);
}

bool UserSettingsDisplayIO::Read(const uint8_t* data, size_t size, DisplaySettings& out) {
    if (!data || size < sizeof(DisplayChunkV1)) {
        return false;
    }
    DisplayChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, kDisplayChunkMagic, sizeof(kDisplayChunkMagic)) != 0) {
        return false;
    }
    if (chunk.version != kDisplayChunkVersion || chunk.crc32 != ChunkCrc(chunk) || chunk.gpu_view > 1 ||
        chunk.gpu_stamp > 1) {
        return false;
    }
    DisplaySettings settings;
    settings.gpu_view = (chunk.gpu_view != 0);
    settings.gpu_stamp = (chunk.gpu_stamp != 0);
    settings.mask_tint = (chunk.mask_tint_hidden == 0);
    settings.brush_preview = (chunk.brush_preview_hidden == 0);
    out = settings;
    return true;
}

} // namespace Draw
