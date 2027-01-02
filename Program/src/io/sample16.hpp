#pragma once

#include <cstdint>

namespace Draw {

// Amostra de 16 bits para 8, com arredondamento: o mesmo que round(v * 255 / 65535).
[[nodiscard]] constexpr uint8_t Sample16To8(uint16_t v) noexcept {
    return static_cast<uint8_t>((uint32_t{v} * 255u + 32895u) >> 16);
}

// O caminho de volta, exato: 0..255 em 0..65535.
[[nodiscard]] constexpr uint16_t Sample8To16(uint8_t v) noexcept {
    return static_cast<uint16_t>(uint32_t{v} * 257u);
}

} // namespace Draw
