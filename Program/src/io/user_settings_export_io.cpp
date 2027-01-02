#include "user_settings_export_io.hpp"
#include "state_crc32.hpp"
#include <cstddef>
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

void CopyExtras(const ExportSettings& from, ExportSettings& to) {
    to.scale_percent = from.scale_percent;
    to.jpeg_quality = from.jpeg_quality;
    to.folder = from.folder;
}

// Página do PDF e profundidade do PSD têm anexo próprio (user_settings_export_document_io.cpp): não
// contam para decidir se estes são gravados.
ExportSettings WithoutDocumentOptions(ExportSettings settings) {
    const ExportSettings standard;
    settings.pdf_page = standard.pdf_page;
    settings.pdf_margin_mm = standard.pdf_margin_mm;
    settings.psd_sixteen_bits = standard.psd_sixteen_bits;
    return settings;
}

// v1 congelado; a pasta vem logo depois. O CRC cobre os campos entre a versão e ele, e a pasta.
struct ExportExtrasV1 {
    char magic[8]{};
    uint32_t version = kExportExtrasVersion;
    uint16_t scale_percent = 0;
    uint16_t jpeg_quality = 0;
    uint32_t folder_bytes = 0;
    uint32_t crc32 = 0;
};
static_assert(std::is_trivially_copyable_v<ExportExtrasV1>);

constexpr size_t kExtrasCrcOffset = offsetof(ExportExtrasV1, scale_percent);
constexpr size_t kExtrasCrcBytes = offsetof(ExportExtrasV1, crc32) - kExtrasCrcOffset;
constexpr int kMaxQuality = 100;

uint32_t ExtrasCrc(const ExportExtrasV1& chunk, const void* folder) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    const uint32_t crc = UpdateCrc32(bytes + kExtrasCrcOffset, kExtrasCrcBytes);
    return ~(chunk.folder_bytes == 0 ? crc : UpdateCrc32(folder, chunk.folder_bytes, crc));
}

} // namespace

void UserSettingsExportIO::WriteExtras(std::ostream& out, const ExportSettings& settings) {
    ExportSettings standard = settings;
    CopyExtras(ExportSettings{}, standard);
    if (standard == settings || settings.folder.size() > kMaxExportFolderBytes) {
        return;
    }
    ExportExtrasV1 chunk{};
    std::memcpy(chunk.magic, kExportExtrasMagic, sizeof(kExportExtrasMagic));
    chunk.scale_percent = static_cast<uint16_t>(settings.scale_percent);
    chunk.jpeg_quality = static_cast<uint16_t>(settings.jpeg_quality);
    chunk.folder_bytes = static_cast<uint32_t>(settings.folder.size());
    chunk.crc32 = ExtrasCrc(chunk, settings.folder.data());
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
    out.write(settings.folder.data(), static_cast<std::streamsize>(settings.folder.size()));
}

bool UserSettingsExportIO::ReadExtras(const uint8_t* data, size_t size, ExportSettings& out) {
    if (!data || size < sizeof(ExportExtrasV1)) {
        return false;
    }
    ExportExtrasV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, kExportExtrasMagic, sizeof(kExportExtrasMagic)) != 0 ||
        chunk.version != kExportExtrasVersion || chunk.folder_bytes > kMaxExportFolderBytes ||
        chunk.folder_bytes > size - sizeof(chunk) || chunk.crc32 != ExtrasCrc(chunk, data + sizeof(chunk))) {
        return false;
    }
    if (chunk.scale_percent < kMinExportScalePercent || chunk.scale_percent > kMaxExportScalePercent ||
        chunk.jpeg_quality < 1 || chunk.jpeg_quality > kMaxQuality) {
        return false;
    }
    out.scale_percent = chunk.scale_percent;
    out.jpeg_quality = chunk.jpeg_quality;
    out.folder.assign(reinterpret_cast<const char*>(data + sizeof(chunk)), chunk.folder_bytes);
    return true;
}

size_t UserSettingsExportIO::ExtrasBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(ExportExtrasV1) ||
        std::memcmp(data, kExportExtrasMagic, sizeof(kExportExtrasMagic)) != 0) {
        return 0;
    }
    ExportExtrasV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    const bool whole = chunk.version == kExportExtrasVersion && chunk.folder_bytes <= size - sizeof(chunk);
    return whole ? sizeof(chunk) + chunk.folder_bytes : 0;
}

void UserSettingsExportIO::Write(std::ostream& out, const ExportSettings& settings) {
    ExportSettings basic = WithoutDocumentOptions(settings);   // o que este anexo não guarda não conta (WriteExtras)
    CopyExtras(ExportSettings{}, basic);
    if (basic == ExportSettings{}) {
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
