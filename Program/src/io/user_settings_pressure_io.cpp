#include "user_settings_pressure_io.hpp"
#include "state_crc32.hpp"
#include "../brush/pressure_curve.hpp"

#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

// Registro de tamanho fixo: lugar para kMaxCurvePoints pontos; os além de `count` vão zerados.
struct PressureChunk {
    char magic[8]{};
    uint32_t version = kPressureChunkVersion;
    uint32_t count = 0;
    double x[kMaxCurvePoints]{};
    double y[kMaxCurvePoints]{};
    uint32_t crc32 = 0;   // de tudo depois do magic/versão
    uint32_t reserved = 0;   // completa o alinhamento dos double: sem bytes soltos no disco
};

static_assert(std::is_trivially_copyable_v<PressureChunk>);
static_assert(sizeof(PressureChunk) == offsetof(PressureChunk, reserved) + sizeof(uint32_t));

constexpr size_t kCrcOffset = offsetof(PressureChunk, count);
constexpr size_t kCrcBytes = offsetof(PressureChunk, crc32) - kCrcOffset;

uint32_t ChunkCrc(const PressureChunk& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

} // namespace

void UserSettingsPressureIO::Write(std::ostream& out, const std::vector<CurvePoint>& curve) {
    if (IsDefaultPressureCurve(curve) || !IsValidPressureCurve(curve)) {
        return;
    }
    PressureChunk chunk{};
    std::memcpy(chunk.magic, kPressureChunkMagic, sizeof(kPressureChunkMagic));
    chunk.count = static_cast<uint32_t>(curve.size());
    for (size_t i = 0; i < curve.size(); ++i) {
        chunk.x[i] = curve[i].x;
        chunk.y[i] = curve[i].y;
    }
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
}

size_t UserSettingsPressureIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(PressureChunk) ||
        std::memcmp(data, kPressureChunkMagic, sizeof(kPressureChunkMagic)) != 0) {
        return 0;
    }
    return sizeof(PressureChunk);
}

bool UserSettingsPressureIO::Read(const uint8_t* data, size_t size, std::vector<CurvePoint>& out) {
    if (!data || size < sizeof(PressureChunk)) {
        return false;
    }
    PressureChunk chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (std::memcmp(chunk.magic, kPressureChunkMagic, sizeof(kPressureChunkMagic)) != 0 ||
        chunk.version != kPressureChunkVersion || chunk.crc32 != ChunkCrc(chunk) ||
        chunk.count > kMaxCurvePoints) {
        return false;
    }
    std::vector<CurvePoint> curve(chunk.count);
    for (size_t i = 0; i < curve.size(); ++i) {
        curve[i] = CurvePoint{chunk.x[i], chunk.y[i]};
    }
    if (!IsValidPressureCurve(curve)) {
        return false;
    }
    out = std::move(curve);
    return true;
}

} // namespace Draw
