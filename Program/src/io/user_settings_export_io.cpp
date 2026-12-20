#include "user_settings_export_io.hpp"
#include "state_crc32.hpp"
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. O CRC cobre os campos depois do magic/versão.
struct ExportChunkV1 {
    char magic[8]{};
    uint32_t version = kExportChunkVersion;
    uint8_t format = 0;
    uint8_t transparent = 0;
    uint8_t per_layer = 0;
    uint8_t scope = 0;
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<ExportChunkV1>);

constexpr size_t kCrcOffset = offsetof(ExportChunkV1, format);
constexpr size_t kCrcBytes = offsetof(ExportChunkV1, crc32) - kCrcOffset;

uint32_t ChunkCrc(const ExportChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

} // namespace

void UserSettingsExportIO::Write(std::ostream& out, const ExportSettings& settings) {
    if (settings == ExportSettings{}) {
        return;
    }
    ExportChunkV1 chunk{};
    std::memcpy(chunk.magic, kExportChunkMagic, sizeof(kExportChunkMagic));
    chunk.format = static_cast<uint8_t>(settings.format);
    chunk.transparent = settings.transparent ? 1 : 0;
    chunk.per_layer = settings.per_layer ? 1 : 0;
    chunk.scope = static_cast<uint8_t>(settings.scope);
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

bool UserSettingsExportIO::Read(const uint8_t* data, size_t size, ExportSettings& out) {
    if (!data || size < sizeof(ExportChunkV1)) {
        return false;
    }
    ExportChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, kExportChunkMagic, sizeof(kExportChunkMagic)) != 0 ||
        chunk.version != kExportChunkVersion || chunk.crc32 != ChunkCrc(chunk)) {
        return false;
    }
    if (chunk.format > static_cast<uint8_t>(kMaxExportFormat) || chunk.transparent > 1 || chunk.per_layer > 1 ||
        chunk.scope > static_cast<uint8_t>(kMaxLayerExportScope)) {
        return false;
    }
    out.format = static_cast<ExportFormat>(chunk.format);
    out.transparent = (chunk.transparent != 0);
    out.per_layer = (chunk.per_layer != 0);
    out.scope = static_cast<LayerExportScope>(chunk.scope);
    return true;
}

size_t UserSettingsExportIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(ExportChunkV1) ||
        std::memcmp(data, kExportChunkMagic, sizeof(kExportChunkMagic)) != 0) {
        return 0;
    }
    ExportChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    return chunk.version == kExportChunkVersion ? sizeof(ExportChunkV1) : 0;
}

} // namespace Draw
