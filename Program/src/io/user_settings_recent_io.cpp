#include "user_settings_recent_io.hpp"
#include "state_crc32.hpp"
#include <algorithm>
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. Depois do cabeçalho vêm `count` caminhos, cada um como tamanho (2 bytes, o menos
// significativo primeiro) + bytes UTF-8. O CRC cobre count, payload_bytes e o payload.
struct RecentChunkV1 {
    char magic[8]{};
    uint32_t version = kRecentChunkVersion;
    uint32_t count = 0;
    uint32_t payload_bytes = 0;
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<RecentChunkV1>);

constexpr size_t kCrcOffset = offsetof(RecentChunkV1, count);
constexpr size_t kCrcPrefixBytes = offsetof(RecentChunkV1, crc32) - kCrcOffset;
constexpr size_t kLengthBytes = 2;
constexpr unsigned kByteBits = 8;
constexpr unsigned kByteMask = 0xFF;

uint32_t ChunkCrc(const RecentChunkV1& chunk, const uint8_t* payload) {
    const auto* head = reinterpret_cast<const uint8_t*>(&chunk) + kCrcOffset;
    const uint32_t crc = UpdateCrc32(head, kCrcPrefixBytes);
    return ~UpdateCrc32(payload, chunk.payload_bytes, crc);
}

bool IsSanePath(const std::string& path) noexcept {
    return !path.empty() && path.size() <= kMaxRecentPathBytes;
}

} // namespace

void UserSettingsRecentIO::Sanitize(RecentFilesData& recent) noexcept {
    std::vector<std::string> kept;
    for (std::string& path : recent.paths) {
        if (kept.size() >= kMaxRecentFiles) {
            break;
        }
        if (IsSanePath(path) && std::find(kept.begin(), kept.end(), path) == kept.end()) {
            kept.push_back(std::move(path));
        }
    }
    recent.paths = std::move(kept);
}

void UserSettingsRecentIO::Add(RecentFilesData& recent, const std::string& path) {
    if (!IsSanePath(path)) {
        return;
    }
    std::erase(recent.paths, path);
    recent.paths.insert(recent.paths.begin(), path);
    Sanitize(recent);
}

void UserSettingsRecentIO::Remove(RecentFilesData& recent, const std::string& path) {
    std::erase(recent.paths, path);
}

void UserSettingsRecentIO::Write(std::ostream& out, const RecentFilesData& recent, const char (&magic)[8]) {
    RecentFilesData sane = recent;
    Sanitize(sane);
    if (sane.paths.empty()) {
        return;
    }
    std::vector<uint8_t> payload;
    for (const std::string& path : sane.paths) {
        const auto length = static_cast<unsigned>(path.size());
        payload.push_back(static_cast<uint8_t>(length & kByteMask));
        payload.push_back(static_cast<uint8_t>((length >> kByteBits) & kByteMask));
        payload.insert(payload.end(), path.begin(), path.end());
    }

    RecentChunkV1 chunk{};
    std::memcpy(chunk.magic, magic, sizeof(magic));
    chunk.count = static_cast<uint32_t>(sane.paths.size());
    chunk.payload_bytes = static_cast<uint32_t>(payload.size());
    chunk.crc32 = ChunkCrc(chunk, payload.data());
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
    out.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
}

bool UserSettingsRecentIO::Read(const uint8_t* data, size_t size, RecentFilesData& out, const char (&magic)[8]) {
    if (!data || size < sizeof(RecentChunkV1)) {
        return false;
    }
    RecentChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, magic, sizeof(magic)) != 0 ||
        chunk.version != kRecentChunkVersion || chunk.count > kMaxRecentFiles) {
        return false;
    }
    const size_t max_payload = static_cast<size_t>(kMaxRecentFiles) * (kLengthBytes + kMaxRecentPathBytes);
    if (chunk.payload_bytes > max_payload || size - sizeof(chunk) < chunk.payload_bytes) {
        return false;
    }
    const uint8_t* payload = data + sizeof(chunk);
    if (chunk.crc32 != ChunkCrc(chunk, payload)) {
        return false;
    }

    RecentFilesData recent;
    size_t cursor = 0;
    for (uint32_t i = 0; i < chunk.count; ++i) {
        if (chunk.payload_bytes - cursor < kLengthBytes) {
            return false;
        }
        const size_t length = static_cast<size_t>(payload[cursor]) |
                              (static_cast<size_t>(payload[cursor + 1]) << kByteBits);
        cursor += kLengthBytes;
        if (length > kMaxRecentPathBytes || chunk.payload_bytes - cursor < length) {
            return false;
        }
        recent.paths.emplace_back(reinterpret_cast<const char*>(payload + cursor), length);
        cursor += length;
    }
    Sanitize(recent);
    out = std::move(recent);
    return true;
}

size_t UserSettingsRecentIO::ChunkBytes(const uint8_t* data, size_t size,
                                        const char (&magic)[8]) noexcept {
    if (!data || size < sizeof(RecentChunkV1) ||
        std::memcmp(data, magic, sizeof(magic)) != 0) {
        return 0;
    }
    RecentChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (chunk.version != kRecentChunkVersion || chunk.payload_bytes > size - sizeof(RecentChunkV1)) {
        return 0;
    }
    return sizeof(RecentChunkV1) + chunk.payload_bytes;
}

} // namespace Draw
