#pragma once

// Codificacao de baixo nivel do protocolo Draw Coop (uso interno de src/net/).
// Little-endian explicito, campo a campo. O leitor tem limite: ler alem do fim marca falha.

#include "coop_protocol.hpp"

#include <array>
#include <cstring>
#include <string>

namespace Draw::Coop {

inline constexpr int kBitsPerByte = 8;

class Writer {
public:
    void U8(uint8_t v) { out_.push_back(v); }
    void U16(uint16_t v) { Le(v, sizeof(v)); }
    void U32(uint32_t v) { Le(v, sizeof(v)); }
    void U64(uint64_t v) { Le(v, sizeof(v)); }
    void I32(int32_t v) { U32(static_cast<uint32_t>(v)); }
    void F64(double v) {
        uint64_t bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));   // IEEE-754 binary64, bit a bit
        U64(bits);
    }
    void Str(const std::string& s) {
        U16(static_cast<uint16_t>(s.size()));
        out_.insert(out_.end(), s.begin(), s.end());
    }
    template <size_t N>
    void Raw(const std::array<uint8_t, N>& a) { out_.insert(out_.end(), a.begin(), a.end()); }
    [[nodiscard]] Bytes Take() { return std::move(out_); }

private:
    void Le(uint64_t v, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            out_.push_back(static_cast<uint8_t>(v >> (i * kBitsPerByte)));
        }
    }
    Bytes out_;
};

// Leitor com limite: qualquer leitura alem do fim marca falha e devolve zero.
class Reader {
public:
    explicit Reader(const Bytes& b) : Reader(b.data(), b.size()) {}
    // Leitura direta de ponteiro: usado pelo FrameDecoder para NAO alocar um Bytes so para o
    // cabecalho de 12 bytes a cada quadro. `data` precisa viver enquanto o Reader existir.
    Reader(const uint8_t* data, size_t size) : data_(data), size_(size) {}

    uint8_t U8() { return static_cast<uint8_t>(Le(sizeof(uint8_t))); }
    uint16_t U16() { return static_cast<uint16_t>(Le(sizeof(uint16_t))); }
    uint32_t U32() { return static_cast<uint32_t>(Le(sizeof(uint32_t))); }
    uint64_t U64() { return Le(sizeof(uint64_t)); }
    int32_t I32() { return static_cast<int32_t>(U32()); }
    double F64() {
        const uint64_t bits = U64();
        double v = 0.0;
        std::memcpy(&v, &bits, sizeof(v));
        return v;
    }
    std::string Str(size_t max_bytes) {
        const uint16_t len = U16();
        if (len > max_bytes || !Has(len)) {
            ok_ = false;
            return {};
        }
        std::string s(reinterpret_cast<const char*>(data_ + pos_), len);
        pos_ += len;
        return s;
    }
    template <size_t N>
    std::array<uint8_t, N> Raw() {
        std::array<uint8_t, N> a{};
        if (!Has(N)) {
            ok_ = false;
            return a;
        }
        std::memcpy(a.data(), data_ + pos_, N);
        pos_ += N;
        return a;
    }
    // Sucesso so se nada falhou E todo o payload foi consumido (sem bytes sobrando).
    [[nodiscard]] bool Done() const noexcept { return ok_ && pos_ == size_; }
    [[nodiscard]] bool Ok() const noexcept { return ok_; }
    [[nodiscard]] size_t Position() const noexcept { return pos_; }

private:
    [[nodiscard]] bool Has(size_t n) const noexcept { return ok_ && size_ - pos_ >= n; }
    uint64_t Le(size_t n) {
        if (!Has(n)) {
            ok_ = false;
            return 0;
        }
        uint64_t v = 0;
        for (size_t i = 0; i < n; ++i) {
            v |= static_cast<uint64_t>(data_[pos_ + i]) << (i * kBitsPerByte);
        }
        pos_ += n;
        return v;
    }
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
    bool ok_ = true;
};

} // namespace Draw::Coop
