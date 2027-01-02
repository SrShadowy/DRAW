#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace Draw {

// Leitura big-endian limitada a uma janela [0, size): nada lê fora do registro atual.
class BigEndianCursor {
public:
    BigEndianCursor(const uint8_t* data, std::size_t size) noexcept : data_(data), size_(size) {}

    [[nodiscard]] std::size_t Remaining() const noexcept { return size_ - pos_; }

    bool Skip(std::size_t n) noexcept {
        if (n > Remaining()) return false;
        pos_ += n;
        return true;
    }

    bool Bytes(uint8_t* out, std::size_t n) noexcept {
        if (n > Remaining()) return false;
        std::memcpy(out, data_ + pos_, n);
        pos_ += n;
        return true;
    }

    bool U8(uint8_t& v) noexcept { return Bytes(&v, 1); }

    bool U16(uint16_t& v) noexcept {
        uint8_t b[2];
        if (!Bytes(b, sizeof(b))) return false;
        v = static_cast<uint16_t>((b[0] << 8) | b[1]);
        return true;
    }

    bool U32(uint32_t& v) noexcept {
        uint8_t b[4];
        if (!Bytes(b, sizeof(b))) return false;
        v = (uint32_t{b[0]} << 24) | (uint32_t{b[1]} << 16) | (uint32_t{b[2]} << 8) | uint32_t{b[3]};
        return true;
    }

    bool U64(uint64_t& v) noexcept {
        uint32_t high = 0;
        uint32_t low = 0;
        if (!U32(high) || !U32(low)) return false;
        v = (uint64_t{high} << 32) | low;
        return true;
    }

    bool F64(double& v) noexcept {
        uint64_t bits = 0;
        if (!U64(bits)) return false;
        v = std::bit_cast<double>(bits);
        return true;
    }

    bool I32(int32_t& v) noexcept {
        uint32_t u = 0;
        if (!U32(u)) return false;
        v = static_cast<int32_t>(u);
        return true;
    }

    // Ponteiro para o próximo byte (para entregar um trecho a um descompressor sem copiar).
    [[nodiscard]] const uint8_t* Position() const noexcept { return data_ + pos_; }

    // Janela dos próximos n bytes (n <= Remaining()); o cursor atual não anda.
    [[nodiscard]] BigEndianCursor Window(std::size_t n) const noexcept { return BigEndianCursor(data_ + pos_, n); }

private:
    const uint8_t* data_;
    std::size_t size_;
    std::size_t pos_ = 0;
};

} // namespace Draw
