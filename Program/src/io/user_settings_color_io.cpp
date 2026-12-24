#include "user_settings_color_io.hpp"
#include "state_crc32.hpp"
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. O CRC cobre os campos depois do magic/versão.
struct ColorChunkV1 {
    char magic[8]{};
    uint32_t version = kColorChunkVersion;
    uint8_t wheel_shape = static_cast<uint8_t>(kDefaultColorWheelShape);
    // F43e: usa um byte que sempre foi gravado zerado, então 0 (arquivo de antes) = lupa ligada.
    uint8_t loupe_off = 0;
    uint8_t pad[2]{};
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<ColorChunkV1>);

constexpr size_t kCrcOffset = offsetof(ColorChunkV1, wheel_shape);
constexpr size_t kCrcBytes = offsetof(ColorChunkV1, crc32) - kCrcOffset;

uint32_t ChunkCrc(const ColorChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

} // namespace

void UserSettingsColorIO::Sanitize(ColorPickerSettings& settings) noexcept {
    if (static_cast<uint8_t>(settings.wheel_shape) >= kColorWheelShapeCount) {
        settings.wheel_shape = kDefaultColorWheelShape;
    }
}

void UserSettingsColorIO::Write(std::ostream& out, const ColorPickerSettings& settings) {
    if (settings == ColorPickerSettings{}) {
        return;
    }
    ColorChunkV1 chunk{};
    std::memcpy(chunk.magic, kColorChunkMagic, sizeof(kColorChunkMagic));
    chunk.wheel_shape = static_cast<uint8_t>(settings.wheel_shape);
    chunk.loupe_off = settings.loupe ? 0 : 1;
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

size_t UserSettingsColorIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(ColorChunkV1) ||
        std::memcmp(data, kColorChunkMagic, sizeof(kColorChunkMagic)) != 0) {
        return 0;
    }
    return sizeof(ColorChunkV1);
}

bool UserSettingsColorIO::Read(const uint8_t* data, size_t size, ColorPickerSettings& out) {
    if (!data || size < sizeof(ColorChunkV1)) {
        return false;
    }
    ColorChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, kColorChunkMagic, sizeof(kColorChunkMagic)) != 0) {
        return false;
    }
    if (chunk.version != kColorChunkVersion || chunk.crc32 != ChunkCrc(chunk) ||
        chunk.wheel_shape >= kColorWheelShapeCount) {
        return false;
    }
    ColorPickerSettings settings;
    settings.wheel_shape = static_cast<ColorWheelShape>(chunk.wheel_shape);
    settings.loupe = chunk.loupe_off == 0;
    out = settings;
    return true;
}

} // namespace Draw
