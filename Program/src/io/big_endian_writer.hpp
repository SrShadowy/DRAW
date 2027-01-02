#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string_view>

namespace Draw {

// Escrita big-endian num fluxo binário: o par de BigEndianCursor para os gravadores. Não confere o
// fluxo a cada valor; quem usa olha Good() ao fim de cada bloco.
class BigEndianWriter {
public:
    explicit BigEndianWriter(std::ostream& out) noexcept : out_(out) {}

    void U8(uint8_t value) { out_.put(static_cast<char>(value)); }
    void U16(uint16_t value) {
        U8(static_cast<uint8_t>(value >> kBitsPerByte));
        U8(static_cast<uint8_t>(value & kByteMask));
    }
    void U32(uint32_t value) {
        U16(static_cast<uint16_t>(value >> kBitsPerHalf));
        U16(static_cast<uint16_t>(value & kHalfMask));
    }
    void U64(uint64_t value) {
        U32(static_cast<uint32_t>(value >> kBitsPerWord));
        U32(static_cast<uint32_t>(value & kWordMask));
    }
    void F64(double value) { U64(std::bit_cast<uint64_t>(value)); }
    void I16(int16_t value) { U16(static_cast<uint16_t>(value)); }
    void I32(int32_t value) { U32(static_cast<uint32_t>(value)); }

    // Quatro caracteres (assinatura ou chave do PSD).
    void Tag(std::string_view tag) { out_.write(tag.data(), kTagBytes); }
    void Bytes(const uint8_t* data, size_t count) {
        out_.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(count));
    }
    void Zeros(size_t count) {
        for (size_t i = 0; i < count; ++i) {
            U8(0);
        }
    }

    [[nodiscard]] std::streamoff Tell() { return static_cast<std::streamoff>(out_.tellp()); }
    // Regrava um U32 já escrito em `at` (um tamanho que só se sabe depois) e volta ao fim.
    void PatchU32(std::streamoff at, uint32_t value) {
        const std::streampos end = out_.tellp();
        out_.seekp(at);
        U32(value);
        out_.seekp(end);
    }
    void PatchU64(std::streamoff at, uint64_t value) {
        const std::streampos end = out_.tellp();
        out_.seekp(at);
        U64(value);
        out_.seekp(end);
    }
    [[nodiscard]] bool Good() const { return out_.good(); }

private:
    static constexpr int kBitsPerByte = 8;
    static constexpr int kBitsPerHalf = 16;
    static constexpr int kBitsPerWord = 32;
    static constexpr uint64_t kWordMask = 0xFFFFFFFF;
    static constexpr uint32_t kByteMask = 0xFF;
    static constexpr uint32_t kHalfMask = 0xFFFF;
    static constexpr std::streamsize kTagBytes = 4;

    std::ostream& out_;
};

} // namespace Draw
