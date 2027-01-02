#include "user_settings_export_document_io.hpp"
#include "state_crc32.hpp"
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. O CRC cobre os campos depois do magic/versão.
struct ExportDocumentChunkV1 {
    char magic[8]{};
    uint32_t version = kExportDocumentChunkVersion;
    uint8_t pdf_page = 0;
    uint8_t pdf_margin_mm = 0;
    uint8_t psd_sixteen_bits = 0;
    uint8_t pad = 0;
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<ExportDocumentChunkV1>);

constexpr size_t kCrcOffset = offsetof(ExportDocumentChunkV1, pdf_page);
constexpr size_t kCrcBytes = offsetof(ExportDocumentChunkV1, crc32) - kCrcOffset;

uint32_t ChunkCrc(const ExportDocumentChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

} // namespace

void UserSettingsExportDocumentIO::Write(std::ostream& out, const ExportSettings& settings) {
    const ExportSettings standard;
    if (settings.pdf_page == standard.pdf_page && settings.pdf_margin_mm == standard.pdf_margin_mm &&
        settings.psd_sixteen_bits == standard.psd_sixteen_bits) {
        return;
    }
    ExportDocumentChunkV1 chunk{};
    std::memcpy(chunk.magic, kExportDocumentChunkMagic, sizeof(kExportDocumentChunkMagic));
    chunk.pdf_page = static_cast<uint8_t>(settings.pdf_page);
    chunk.pdf_margin_mm = static_cast<uint8_t>(settings.pdf_margin_mm);
    chunk.psd_sixteen_bits = settings.psd_sixteen_bits ? 1 : 0;
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

bool UserSettingsExportDocumentIO::Read(const uint8_t* data, size_t size, ExportSettings& out) {
    if (!data || size < sizeof(ExportDocumentChunkV1)) {
        return false;
    }
    ExportDocumentChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, kExportDocumentChunkMagic, sizeof(kExportDocumentChunkMagic)) != 0 ||
        chunk.version != kExportDocumentChunkVersion || chunk.crc32 != ChunkCrc(chunk) ||
        chunk.pdf_page > static_cast<uint8_t>(kMaxPdfPageSize) || chunk.pdf_margin_mm > kMaxPdfMarginMm ||
        chunk.psd_sixteen_bits > 1) {
        return false;
    }
    out.pdf_page = static_cast<PdfPageSize>(chunk.pdf_page);
    out.pdf_margin_mm = chunk.pdf_margin_mm;
    out.psd_sixteen_bits = chunk.psd_sixteen_bits != 0;
    return true;
}

} // namespace Draw
