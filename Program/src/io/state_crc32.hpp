#pragma once

#include <cstddef>
#include <cstdint>

namespace Draw {

[[nodiscard]] inline uint32_t UpdateCrc32(const void* data, size_t len, uint32_t seed = 0xFFFFFFFFu) noexcept {
    const auto* bytes = static_cast<const uint8_t*>(data);
    uint32_t crc = seed;
    for (size_t i = 0; i < len; ++i) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit) {
            uint32_t mask = static_cast<uint32_t>(-(static_cast<int32_t>(crc & 1u)));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return crc;
}

[[nodiscard]] inline uint32_t ComputeCrc32(const void* data, size_t len) noexcept {
    return ~UpdateCrc32(data, len, 0xFFFFFFFFu);
}

} // namespace Draw
