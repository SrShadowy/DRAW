#include "user_settings_favorites_io.hpp"
#include "state_crc32.hpp"
#include <algorithm>
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. Depois do cabeçalho vêm `count` ids, cada um como tamanho (2 bytes, o menos
// significativo primeiro) + bytes UTF-8. O CRC cobre count, payload_bytes e o payload.
struct FavoritesChunkV1 {
    char magic[8]{};
    uint32_t version = kFavoritesChunkVersion;
    uint32_t count = 0;
    uint32_t payload_bytes = 0;
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<FavoritesChunkV1>);

constexpr size_t kCrcOffset = offsetof(FavoritesChunkV1, count);
constexpr size_t kCrcPrefixBytes = offsetof(FavoritesChunkV1, crc32) - kCrcOffset;
constexpr size_t kLengthBytes = 2;
constexpr unsigned kByteBits = 8;
constexpr unsigned kByteMask = 0xFF;

uint32_t ChunkCrc(const FavoritesChunkV1& chunk, const uint8_t* payload) {
    const auto* head = reinterpret_cast<const uint8_t*>(&chunk) + kCrcOffset;
    const uint32_t crc = UpdateCrc32(head, kCrcPrefixBytes);
    return ~UpdateCrc32(payload, chunk.payload_bytes, crc);
}

bool IsSaneId(const std::string& preset_id) noexcept {
    return !preset_id.empty() && preset_id.size() <= kMaxFavoriteIdBytes;
}

} // namespace

void UserSettingsFavoritesIO::Sanitize(FavoritePresetsData& favorites) noexcept {
    std::vector<std::string> kept;
    for (std::string& preset_id : favorites.preset_ids) {
        if (kept.size() >= kMaxFavoritePresets) {
            break;
        }
        if (IsSaneId(preset_id) &&
            std::find(kept.begin(), kept.end(), preset_id) == kept.end()) {
            kept.push_back(std::move(preset_id));
        }
    }
    favorites.preset_ids = std::move(kept);
}

void UserSettingsFavoritesIO::Write(std::ostream& out, const FavoritePresetsData& favorites) {
    FavoritePresetsData sane = favorites;
    Sanitize(sane);
    if (sane.preset_ids.empty()) {
        return;
    }
    std::vector<uint8_t> payload;
    for (const std::string& preset_id : sane.preset_ids) {
        const auto length = static_cast<unsigned>(preset_id.size());
        payload.push_back(static_cast<uint8_t>(length & kByteMask));
        payload.push_back(static_cast<uint8_t>((length >> kByteBits) & kByteMask));
        payload.insert(payload.end(), preset_id.begin(), preset_id.end());
    }

    FavoritesChunkV1 chunk{};
    std::memcpy(chunk.magic, kFavoritesChunkMagic, sizeof(kFavoritesChunkMagic));
    chunk.count = static_cast<uint32_t>(sane.preset_ids.size());
    chunk.payload_bytes = static_cast<uint32_t>(payload.size());
    chunk.crc32 = ChunkCrc(chunk, payload.data());
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
    out.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
}

bool UserSettingsFavoritesIO::Read(const uint8_t* data, size_t size, FavoritePresetsData& out) {
    if (!data || size < sizeof(FavoritesChunkV1)) {
        return false;
    }
    FavoritesChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, kFavoritesChunkMagic, sizeof(kFavoritesChunkMagic)) != 0 ||
        chunk.version != kFavoritesChunkVersion || chunk.count > kMaxFavoritePresets) {
        return false;
    }
    const size_t max_payload = static_cast<size_t>(kMaxFavoritePresets) * (kLengthBytes + kMaxFavoriteIdBytes);
    if (chunk.payload_bytes > max_payload || size - sizeof(chunk) < chunk.payload_bytes) {
        return false;
    }
    const uint8_t* payload = data + sizeof(chunk);
    if (chunk.crc32 != ChunkCrc(chunk, payload)) {
        return false;
    }

    FavoritePresetsData favorites;
    size_t cursor = 0;
    for (uint32_t i = 0; i < chunk.count; ++i) {
        if (chunk.payload_bytes - cursor < kLengthBytes) {
            return false;
        }
        const size_t length = static_cast<size_t>(payload[cursor]) |
                              (static_cast<size_t>(payload[cursor + 1]) << kByteBits);
        cursor += kLengthBytes;
        if (length > kMaxFavoriteIdBytes || chunk.payload_bytes - cursor < length) {
            return false;
        }
        favorites.preset_ids.emplace_back(reinterpret_cast<const char*>(payload + cursor), length);
        cursor += length;
    }
    Sanitize(favorites);
    out = std::move(favorites);
    return true;
}

size_t UserSettingsFavoritesIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(FavoritesChunkV1) ||
        std::memcmp(data, kFavoritesChunkMagic, sizeof(kFavoritesChunkMagic)) != 0) {
        return 0;
    }
    FavoritesChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (chunk.version != kFavoritesChunkVersion || chunk.payload_bytes > size - sizeof(FavoritesChunkV1)) {
        return 0;
    }
    return sizeof(FavoritesChunkV1) + chunk.payload_bytes;
}

} // namespace Draw
