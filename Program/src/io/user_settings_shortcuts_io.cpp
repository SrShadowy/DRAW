#include "user_settings_shortcuts_io.hpp"
#include "state_crc32.hpp"
#include <cstring>
#include <string>
#include <type_traits>

namespace Draw {

namespace {

// v1 congelado. Payload: `record_count` registros, cada um com o id da acao seguido dos
// kShortcutSlotsPerAction textos de tecla; todo texto e (uint16 tamanho, bytes).
struct ShortcutChunkHeaderV1 {
    char magic[8]{};
    uint32_t version = kShortcutChunkVersion;
    uint32_t record_count = 0;
    uint32_t payload_bytes = 0;
    uint32_t payload_crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<ShortcutChunkHeaderV1>);

using TextLength = uint16_t;

void AppendText(std::string& payload, const std::string& text) {
    const auto len = static_cast<TextLength>(text.size());
    payload.append(reinterpret_cast<const char*>(&len), sizeof(len));
    payload.append(text);
}

bool ReadText(const uint8_t* data, size_t size, size_t& cursor, std::string& text) {
    TextLength len = 0;
    if (size - cursor < sizeof(len)) {
        return false;
    }
    std::memcpy(&len, data + cursor, sizeof(len));
    cursor += sizeof(len);
    if (len > kMaxShortcutTextBytes || size - cursor < len) {
        return false;
    }
    text.assign(reinterpret_cast<const char*>(data + cursor), len);
    cursor += len;
    return true;
}

} // namespace

void UserSettingsShortcutsIO::Write(std::ostream& out,
                                    const std::vector<ShortcutOverrideRecord>& records) {
    if (records.empty()) {
        return;
    }
    std::string payload;
    for (const auto& record : records) {
        AppendText(payload, record.action_key);
        for (const auto& key : record.keys) {
            AppendText(payload, key);
        }
    }

    ShortcutChunkHeaderV1 hdr{};
    std::memcpy(hdr.magic, kShortcutChunkMagic, sizeof(kShortcutChunkMagic));
    hdr.record_count = static_cast<uint32_t>(records.size());
    hdr.payload_bytes = static_cast<uint32_t>(payload.size());
    hdr.payload_crc32 = ~UpdateCrc32(payload.data(), payload.size());

    out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
}

size_t UserSettingsShortcutsIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(ShortcutChunkHeaderV1)) {
        return 0;
    }
    ShortcutChunkHeaderV1 hdr{};
    std::memcpy(&hdr, data, sizeof(hdr));
    if (std::memcmp(hdr.magic, kShortcutChunkMagic, sizeof(kShortcutChunkMagic)) != 0) {
        return 0;
    }
    if (hdr.payload_bytes > size - sizeof(hdr)) {
        return 0;
    }
    return sizeof(hdr) + hdr.payload_bytes;
}

bool UserSettingsShortcutsIO::Read(const uint8_t* data, size_t size,
                                   std::vector<ShortcutOverrideRecord>& out) {
    if (!data || size < sizeof(ShortcutChunkHeaderV1)) {
        return false;
    }
    ShortcutChunkHeaderV1 hdr{};
    std::memcpy(&hdr, data, sizeof(hdr));
    if (std::memcmp(hdr.magic, kShortcutChunkMagic, sizeof(kShortcutChunkMagic)) != 0) {
        return false;
    }
    if (hdr.version != kShortcutChunkVersion || hdr.record_count > kMaxShortcutOverrides) {
        return false;
    }
    const uint8_t* payload = data + sizeof(hdr);
    const size_t available = size - sizeof(hdr);
    if (hdr.payload_bytes > available) {
        return false;
    }
    if ((~UpdateCrc32(payload, hdr.payload_bytes)) != hdr.payload_crc32) {
        return false;
    }

    std::vector<ShortcutOverrideRecord> records(hdr.record_count);
    size_t cursor = 0;
    for (auto& record : records) {
        if (!ReadText(payload, hdr.payload_bytes, cursor, record.action_key)) {
            return false;
        }
        for (auto& key : record.keys) {
            if (!ReadText(payload, hdr.payload_bytes, cursor, key)) {
                return false;
            }
        }
    }
    if (cursor != hdr.payload_bytes) {
        return false;
    }
    out = std::move(records);
    return true;
}

} // namespace Draw
