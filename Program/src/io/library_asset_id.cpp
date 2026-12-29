#include "library_asset_id.hpp"
#include "state_crc32.hpp"

#include <cstdint>
#include <cstdio>
#include <random>

namespace Draw {

namespace {

constexpr std::size_t kIdNameMaxChars = 32;
constexpr std::size_t kHexChars = 8;   // um uint32_t

// Minúsculas ASCII, algarismos, '_' e '-': o que todo sistema de arquivos distingue.
std::string SafeStem(const std::string& text, std::size_t max_chars) {
    std::string stem;
    for (const char ch : text) {
        if (stem.size() >= max_chars) {
            break;
        }
        const bool upper = ch >= 'A' && ch <= 'Z';
        const bool safe = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
        stem.push_back(upper ? static_cast<char>(ch - 'A' + 'a') : (safe ? ch : '_'));
    }
    return stem;
}

std::string Hex(uint32_t value) {
    char text[kHexChars + 1];
    std::snprintf(text, sizeof(text), "%08x", static_cast<unsigned>(value));
    return text;
}

} // namespace

std::string NewLibraryAssetId(const std::string& name) {
    std::random_device random;
    return SafeStem(name, kIdNameMaxChars) + "_" + Hex(random()) + Hex(random());
}

std::string LibraryAssetFileName(const std::string& id, const std::string& extension) {
    std::string stem = SafeStem(id, kLibraryAssetFileStemMaxChars);
    if (stem != id || stem.empty()) {
        stem += "-" + Hex(ComputeCrc32(id.data(), id.size()));
    }
    return stem + extension;
}

} // namespace Draw
