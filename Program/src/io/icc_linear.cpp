#include "icc_linear.hpp"
#include "big_endian_cursor.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace Draw {

namespace {

// Estrutura do ICC: cabeçalho, contagem de tags e, por tag, nome + posição + tamanho.
constexpr size_t kIccHeaderBytes = 128;
constexpr uint32_t kMaxIccTags = 100;
constexpr uint16_t kIccGammaOne = 0x0100;   // u8.8

constexpr size_t kLinearLevels = 65536;

std::array<uint8_t, kLinearLevels> BuildLinearTable() {
    // Curva do sRGB (IEC 61966-2-1).
    constexpr double kLinearLimit = 0.0031308;
    constexpr double kLinearSlope = 12.92;
    constexpr double kGamma = 1.0 / 2.4;
    constexpr double kScale = 1.055;
    constexpr double kOffset = 0.055;
    std::array<uint8_t, kLinearLevels> table{};
    for (size_t i = 0; i < kLinearLevels; ++i) {
        const double v = static_cast<double>(i) / (kLinearLevels - 1);
        const double s = v <= kLinearLimit ? v * kLinearSlope : kScale * std::pow(v, kGamma) - kOffset;
        table[i] = static_cast<uint8_t>(std::lround(std::clamp(s, 0.0, 1.0) * 255.0));
    }
    return table;
}

bool CurveIsLinear(BigEndianCursor cur) noexcept {
    uint8_t type[4]{};
    uint32_t count = 0;
    if (!cur.Bytes(type, sizeof(type)) || std::memcmp(type, "curv", sizeof(type)) != 0 || !cur.Skip(4)
        || !cur.U32(count)) {
        return false;
    }
    uint16_t gamma = 0;
    return count == 0 || (count == 1 && cur.U16(gamma) && gamma == kIccGammaOne);
}

} // namespace

bool IccIsLinear(const std::vector<uint8_t>& icc) noexcept {
    const BigEndianCursor file(icc.data(), icc.size());
    BigEndianCursor tags = file;
    uint32_t count = 0;
    if (!tags.Skip(kIccHeaderBytes) || !tags.U32(count) || count > kMaxIccTags) {
        return false;
    }
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t name[4]{};
        uint32_t offset = 0;
        uint32_t size = 0;
        if (!tags.Bytes(name, sizeof(name)) || !tags.U32(offset) || !tags.U32(size)) {
            return false;
        }
        // Curva do vermelho (as três são iguais nos perfis lineares) ou a do cinza.
        if (std::memcmp(name, "rTRC", sizeof(name)) == 0 || std::memcmp(name, "kTRC", sizeof(name)) == 0) {
            BigEndianCursor curve = file;
            return curve.Skip(offset) && CurveIsLinear(curve);
        }
    }
    return false;
}

uint8_t LinearToSrgb8(uint16_t linear) noexcept {
    static const std::array<uint8_t, kLinearLevels> kTable = BuildLinearTable();
    return kTable[linear];
}

} // namespace Draw
