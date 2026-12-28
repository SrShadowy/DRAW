#include "user_settings_rooms_io.hpp"
#include "state_crc32.hpp"
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. O CRC cobre os campos depois do magic/versão.
struct RoomServerChunkV1 {
    char magic[8]{};
    uint32_t version = kRoomServerChunkVersion;
    char server[kMaxRoomServerBytes + 2]{};   // termina em zero; o resto alinha o CRC
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<RoomServerChunkV1>);

constexpr size_t kCrcOffset = offsetof(RoomServerChunkV1, server);
constexpr size_t kCrcBytes = offsetof(RoomServerChunkV1, crc32) - kCrcOffset;

uint32_t ChunkCrc(const RoomServerChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

} // namespace

void UserSettingsRoomsIO::Write(std::ostream& out, const std::string& server) {
    if (server.empty() || server.size() > kMaxRoomServerBytes) {
        return;
    }
    RoomServerChunkV1 chunk{};
    std::memcpy(chunk.magic, kRoomServerChunkMagic, sizeof(kRoomServerChunkMagic));
    std::memcpy(chunk.server, server.data(), server.size());
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

size_t UserSettingsRoomsIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(RoomServerChunkV1) ||
        std::memcmp(data, kRoomServerChunkMagic, sizeof(kRoomServerChunkMagic)) != 0) {
        return 0;
    }
    return sizeof(RoomServerChunkV1);
}

bool UserSettingsRoomsIO::Read(const uint8_t* data, size_t size, std::string& out) {
    if (ChunkBytes(data, size) == 0) {
        return false;
    }
    RoomServerChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    // O texto tem de terminar dentro do campo.
    if (chunk.version != kRoomServerChunkVersion || chunk.crc32 != ChunkCrc(chunk) ||
        chunk.server[sizeof(chunk.server) - 1] != 0) {
        return false;
    }
    out = chunk.server;
    return true;
}

} // namespace Draw
