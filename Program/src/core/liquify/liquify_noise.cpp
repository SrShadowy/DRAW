#include "liquify_noise.hpp"
#include <cmath>
#include <limits>

namespace Draw {

namespace {

// Um canal por sorteio independente na mesma célula.
enum class Channel : uint32_t { CenterX = 1, CenterY, Push, LeanX, LeanY, WaveX, WaveY };

// Embaralha a célula e o canal em 32 bits (multiplicadores ímpares e deslocamentos do MurmurHash3).
[[nodiscard]] uint32_t HashCell(int32_t cx, int32_t cy, Channel channel) noexcept {
    constexpr uint32_t kMulX = 0x9E3779B1u;
    constexpr uint32_t kMulY = 0x85EBCA77u;
    constexpr uint32_t kMulChannel = 0xC2B2AE3Du;
    constexpr uint32_t kFinalMulA = 0x85EBCA6Bu;
    constexpr uint32_t kFinalMulB = 0xC2B2AE35u;
    constexpr int kOuterShift = 16;
    constexpr int kInnerShift = 13;
    uint32_t h = static_cast<uint32_t>(cx) * kMulX;
    h ^= static_cast<uint32_t>(cy) * kMulY + (h >> kOuterShift);
    h += static_cast<uint32_t>(channel) * kMulChannel;
    h ^= h >> kOuterShift;
    h *= kFinalMulA;
    h ^= h >> kInnerShift;
    h *= kFinalMulB;
    h ^= h >> kOuterShift;
    return h;
}

// 0 a 1 (sem chegar a 1).
[[nodiscard]] double Unit(int32_t cx, int32_t cy, Channel channel) noexcept {
    constexpr double kHashRange = 4294967296;   // 2^32
    return static_cast<double>(HashCell(cx, cy, channel)) / kHashRange;
}

// -1 a 1.
[[nodiscard]] double Signed(int32_t cx, int32_t cy, Channel channel) noexcept {
    return 2 * Unit(cx, cy, channel) - 1;
}

} // namespace

LiquifyShard LiquifyShardAt(Vec2 pos, double shard_px) noexcept {
    // Cada célula da grade tem um centro sorteado; o ponto pertence ao centro mais perto.
    constexpr int32_t kNeighborCells = 1;
    const double u = pos.x / shard_px;
    const double v = pos.y / shard_px;
    const int32_t cx = static_cast<int32_t>(std::floor(u));
    const int32_t cy = static_cast<int32_t>(std::floor(v));
    double nearest = std::numeric_limits<double>::max();
    int32_t best_x = cx;
    int32_t best_y = cy;
    for (int32_t y = cy - kNeighborCells; y <= cy + kNeighborCells; ++y) {
        for (int32_t x = cx - kNeighborCells; x <= cx + kNeighborCells; ++x) {
            const Vec2 to_center(x + Unit(x, y, Channel::CenterX) - u, y + Unit(x, y, Channel::CenterY) - v);
            const double distance = to_center.LengthSquared();
            if (distance < nearest) {
                nearest = distance;
                best_x = x;
                best_y = y;
            }
        }
    }
    LiquifyShard shard;
    shard.push = Unit(best_x, best_y, Channel::Push);
    shard.lean = Vec2(Signed(best_x, best_y, Channel::LeanX), Signed(best_x, best_y, Channel::LeanY));
    return shard;
}

Vec2 LiquifyWaveAt(Vec2 pos, double period_px) noexcept {
    const double u = pos.x / period_px;
    const double v = pos.y / period_px;
    const int32_t cx = static_cast<int32_t>(std::floor(u));
    const int32_t cy = static_cast<int32_t>(std::floor(v));
    const auto ease = [](double t) { return t * t * (3 - 2 * t); };
    const double fx = ease(u - cx);
    const double fy = ease(v - cy);
    const auto channel_at = [&](Channel channel) {
        const double top = Signed(cx, cy, channel) * (1 - fx) + Signed(cx + 1, cy, channel) * fx;
        const double bottom = Signed(cx, cy + 1, channel) * (1 - fx) + Signed(cx + 1, cy + 1, channel) * fx;
        return top * (1 - fy) + bottom * fy;
    };
    return Vec2(channel_at(Channel::WaveX), channel_at(Channel::WaveY));
}

} // namespace Draw
