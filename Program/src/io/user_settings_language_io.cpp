#include "user_settings_language_io.hpp"
#include "state_crc32.hpp"
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. O CRC cobre os campos depois do magic/versão.
struct LanguageChunkV1 {
    char magic[8]{};
    uint32_t version = kLanguageChunkVersion;
    uint8_t language = 0;
    uint8_t pad[3]{};
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<LanguageChunkV1>);

constexpr size_t kCrcOffset = offsetof(LanguageChunkV1, language);
constexpr size_t kCrcBytes = offsetof(LanguageChunkV1, crc32) - kCrcOffset;

uint32_t ChunkCrc(const LanguageChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

} // namespace

void UserSettingsLanguageIO::Write(std::ostream& out, UiLanguage language) {
    if (language == UiLanguage::Unset) {
        return;
    }
    LanguageChunkV1 chunk{};
    std::memcpy(chunk.magic, kLanguageChunkMagic, sizeof(kLanguageChunkMagic));
    chunk.language = static_cast<uint8_t>(language);
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

size_t UserSettingsLanguageIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(LanguageChunkV1) ||
        std::memcmp(data, kLanguageChunkMagic, sizeof(kLanguageChunkMagic)) != 0) {
        return 0;
    }
    return sizeof(LanguageChunkV1);
}

bool UserSettingsLanguageIO::Read(const uint8_t* data, size_t size, UiLanguage& out) {
    if (ChunkBytes(data, size) == 0) {
        return false;
    }
    LanguageChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (chunk.version != kLanguageChunkVersion || chunk.crc32 != ChunkCrc(chunk) ||
        chunk.language >= kUiLanguageCount) {
        return false;
    }
    out = static_cast<UiLanguage>(chunk.language);
    return true;
}

} // namespace Draw
