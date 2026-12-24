#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace Draw {

// Hash rápido de conteúdo (FNV-1a em palavras de 8 bytes), só para saber se dois conteúdos desta
// sessão são o mesmo. Não vai para arquivo nem para a rede.
inline constexpr uint64_t kContentHashStart = 14695981039346656037ULL;

inline void HashContent(uint64_t& h, const void* data, std::size_t len) noexcept {
    constexpr uint64_t kPrime = 1099511628211ULL;
    const auto* p = static_cast<const uint8_t*>(data);
    std::size_t i = 0;
    for (; i + sizeof(uint64_t) <= len; i += sizeof(uint64_t)) {
        uint64_t word = 0;
        std::memcpy(&word, p + i, sizeof(uint64_t));
        h ^= word;
        h *= kPrime;
    }
    for (; i < len; ++i) {
        h ^= p[i];
        h *= kPrime;
    }
}

} // namespace Draw
