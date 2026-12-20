#include "user_settings_strip_io.hpp"
#include "state_crc32.hpp"
#include <algorithm>
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. Depois do cabeçalho vêm `count` entradas, cada uma como 1 byte de tipo (0 fixa,
// 1 atalho) + tamanho (2 bytes, o menos significativo primeiro) + bytes UTF-8. O CRC cobre count,
// payload_bytes e o payload.
struct StripChunkV1 {
    char magic[8]{};
    uint32_t version = kStripChunkVersion;
    uint32_t count = 0;
    uint32_t payload_bytes = 0;
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<StripChunkV1>);

constexpr size_t kCrcOffset = offsetof(StripChunkV1, count);
constexpr size_t kCrcPrefixBytes = offsetof(StripChunkV1, crc32) - kCrcOffset;
constexpr size_t kLengthBytes = 2;
constexpr unsigned kByteBits = 8;
constexpr unsigned kByteMask = 0xFF;
constexpr uint8_t kFixedKind = 0;
constexpr uint8_t kFavoriteKind = 1;

uint32_t ChunkCrc(const StripChunkV1& chunk, const uint8_t* payload) {
    const auto* head = reinterpret_cast<const uint8_t*>(&chunk) + kCrcOffset;
    const uint32_t crc = UpdateCrc32(head, kCrcPrefixBytes);
    return ~UpdateCrc32(payload, chunk.payload_bytes, crc);
}

bool IsSaneKey(const std::string& key) noexcept {
    return !key.empty() && key.size() <= kMaxStripEntryKeyBytes;
}

} // namespace

void UserSettingsStripIO::Sanitize(ToolStripOrderData& order) noexcept {
    std::vector<StripEntryData> kept;
    for (StripEntryData& entry : order.entries) {
        if (kept.size() >= kMaxStripEntries) {
            break;
        }
        const bool known = std::find(kept.begin(), kept.end(), entry) != kept.end();
        if (IsSaneKey(entry.key) && !known) {
            kept.push_back(std::move(entry));
        }
    }
    order.entries = std::move(kept);
}

void UserSettingsStripIO::Write(std::ostream& out, const ToolStripOrderData& order) {
    ToolStripOrderData sane = order;
    Sanitize(sane);
    if (sane.entries.empty()) {
        return;
    }
    std::vector<uint8_t> payload;
    for (const StripEntryData& entry : sane.entries) {
        const auto length = static_cast<unsigned>(entry.key.size());
        payload.push_back(entry.is_favorite ? kFavoriteKind : kFixedKind);
        payload.push_back(static_cast<uint8_t>(length & kByteMask));
        payload.push_back(static_cast<uint8_t>((length >> kByteBits) & kByteMask));
        payload.insert(payload.end(), entry.key.begin(), entry.key.end());
    }

    StripChunkV1 chunk{};
    std::memcpy(chunk.magic, kStripChunkMagic, sizeof(kStripChunkMagic));
    chunk.count = static_cast<uint32_t>(sane.entries.size());
    chunk.payload_bytes = static_cast<uint32_t>(payload.size());
    chunk.crc32 = ChunkCrc(chunk, payload.data());
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
    out.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
}

bool UserSettingsStripIO::Read(const uint8_t* data, size_t size, ToolStripOrderData& out) {
    if (!data || size < sizeof(StripChunkV1)) {
        return false;
    }
    StripChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, kStripChunkMagic, sizeof(kStripChunkMagic)) != 0 ||
        chunk.version != kStripChunkVersion || chunk.count > kMaxStripEntries) {
        return false;
    }
    const size_t max_payload =
        static_cast<size_t>(kMaxStripEntries) * (1 + kLengthBytes + kMaxStripEntryKeyBytes);
    if (chunk.payload_bytes > max_payload || size - sizeof(chunk) < chunk.payload_bytes) {
        return false;
    }
    const uint8_t* payload = data + sizeof(chunk);
    if (chunk.crc32 != ChunkCrc(chunk, payload)) {
        return false;
    }

    ToolStripOrderData order;
    size_t cursor = 0;
    for (uint32_t i = 0; i < chunk.count; ++i) {
        if (chunk.payload_bytes - cursor < 1 + kLengthBytes) {
            return false;
        }
        const uint8_t kind = payload[cursor];
        const size_t length = static_cast<size_t>(payload[cursor + 1]) |
                              (static_cast<size_t>(payload[cursor + 2]) << kByteBits);
        cursor += 1 + kLengthBytes;
        if (kind > kFavoriteKind || length > kMaxStripEntryKeyBytes ||
            chunk.payload_bytes - cursor < length) {
            return false;
        }
        StripEntryData entry;
        entry.is_favorite = kind == kFavoriteKind;
        entry.key.assign(reinterpret_cast<const char*>(payload + cursor), length);
        cursor += length;
        order.entries.push_back(std::move(entry));
    }
    Sanitize(order);
    out = std::move(order);
    return true;
}

size_t UserSettingsStripIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(StripChunkV1) ||
        std::memcmp(data, kStripChunkMagic, sizeof(kStripChunkMagic)) != 0) {
        return 0;
    }
    StripChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (chunk.version != kStripChunkVersion ||
        chunk.payload_bytes > size - sizeof(StripChunkV1)) {
        return 0;
    }
    return sizeof(StripChunkV1) + chunk.payload_bytes;
}

} // namespace Draw
