#include "user_settings_palette_io.hpp"

#include "state_crc32.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

struct PaletteChunkV1 {
    char magic[8]{};
    uint32_t version = kPaletteChunkVersion;
    uint32_t recent_count = 0;
    uint32_t palette_count = 0;
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<PaletteChunkV1>);

constexpr size_t kCrcOffset = offsetof(PaletteChunkV1, recent_count);
constexpr size_t kCrcPrefixBytes = offsetof(PaletteChunkV1, crc32) - kCrcOffset;

void AppendColor(std::vector<uint8_t>& bytes, Color32 c) {
    bytes.push_back(c.r);
    bytes.push_back(c.g);
    bytes.push_back(c.b);
    bytes.push_back(c.a);
}

std::vector<uint8_t> CrcInput(const PaletteChunkV1& chunk, const uint8_t* payload) {
    std::vector<uint8_t> bytes;
    const auto* head = reinterpret_cast<const uint8_t*>(&chunk) + kCrcOffset;
    bytes.assign(head, head + kCrcPrefixBytes);
    const size_t payload_bytes = 4u * (static_cast<size_t>(chunk.recent_count) +
                                       static_cast<size_t>(chunk.palette_count));
    bytes.insert(bytes.end(), payload, payload + payload_bytes);
    return bytes;
}

bool CountsSane(const PaletteChunkV1& chunk) noexcept {
    return chunk.recent_count <= kMaxRecentColors &&
           chunk.palette_count <= kMaxImagePaletteColors;
}

} // namespace

void UserSettingsPaletteIO::Sanitize(PaletteData& palette) noexcept {
    if (palette.recent_colors.size() > kMaxRecentColors) {
        palette.recent_colors.resize(kMaxRecentColors);
    }
    if (palette.image_palette.size() > kMaxImagePaletteColors) {
        palette.image_palette.resize(kMaxImagePaletteColors);
    }
}

void UserSettingsPaletteIO::Write(std::ostream& out, const PaletteData& palette) {
    PaletteData sane = palette;
    Sanitize(sane);
    if (sane.recent_colors.empty() && sane.image_palette.empty()) {
        return;
    }
    PaletteChunkV1 chunk{};
    std::memcpy(chunk.magic, kPaletteChunkMagic, sizeof(kPaletteChunkMagic));
    chunk.recent_count = static_cast<uint32_t>(sane.recent_colors.size());
    chunk.palette_count = static_cast<uint32_t>(sane.image_palette.size());

    std::vector<uint8_t> payload;
    payload.reserve(4u * (static_cast<size_t>(chunk.recent_count) + chunk.palette_count));
    for (Color32 c : sane.recent_colors) {
        AppendColor(payload, c);
    }
    for (Color32 c : sane.image_palette) {
        AppendColor(payload, c);
    }
    const std::vector<uint8_t> crc_input = CrcInput(chunk, payload.data());
    chunk.crc32 = ~UpdateCrc32(crc_input.data(), crc_input.size());

    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));
    if (!payload.empty()) {
        out.write(reinterpret_cast<const char*>(payload.data()),
                  static_cast<std::streamsize>(payload.size()));
    }
}

size_t UserSettingsPaletteIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(PaletteChunkV1) ||
        std::memcmp(data, kPaletteChunkMagic, sizeof(kPaletteChunkMagic)) != 0) {
        return 0;
    }
    PaletteChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    if (chunk.version != kPaletteChunkVersion || !CountsSane(chunk)) {
        return 0;
    }
    const size_t expected = sizeof(chunk) +
                            4u * (static_cast<size_t>(chunk.recent_count) + chunk.palette_count);
    return expected <= size ? expected : 0;
}

bool UserSettingsPaletteIO::Read(const uint8_t* data, size_t size, PaletteData& out) {
    const size_t total = ChunkBytes(data, size);
    if (total == 0) {
        return false;
    }
    PaletteChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    const uint8_t* payload = data + sizeof(chunk);
    const std::vector<uint8_t> crc_input = CrcInput(chunk, payload);
    if (chunk.crc32 != ~UpdateCrc32(crc_input.data(), crc_input.size())) {
        return false;
    }
    PaletteData palette;
    size_t cursor = 0;
    const auto read_color = [payload, &cursor]() {
        const Color32 c(payload[cursor], payload[cursor + 1], payload[cursor + 2], payload[cursor + 3]);
        cursor += 4;
        return c;
    };
    palette.recent_colors.reserve(chunk.recent_count);
    for (uint32_t i = 0; i < chunk.recent_count; ++i) {
        palette.recent_colors.push_back(read_color());
    }
    palette.image_palette.reserve(chunk.palette_count);
    for (uint32_t i = 0; i < chunk.palette_count; ++i) {
        palette.image_palette.push_back(read_color());
    }
    Sanitize(palette);
    out = std::move(palette);
    return true;
}

namespace {

// Histograma da extração: 5 bits por canal (descarta os 3 de baixo), 2^15 caixas.
constexpr uint32_t kPaletteChannelBits = 5;
constexpr uint32_t kPaletteDroppedBits = 8 - kPaletteChannelBits;
constexpr size_t kPaletteBucketCount = size_t{1} << (3 * kPaletteChannelBits);

} // namespace

std::vector<Color32> ExtractPalette(const uint8_t* rgba, size_t pixel_count, uint32_t max_colors) {
    // Somas em 64 bits: em 32 estouravam com ~16,8 milhões de pixels da mesma cor (imagem 8K lisa).
    struct Bucket {
        uint32_t key = 0;
        uint64_t count = 0;
        uint64_t sum_r = 0;
        uint64_t sum_g = 0;
        uint64_t sum_b = 0;
        uint64_t sum_a = 0;
    };
    if (!rgba || max_colors == 0) {
        return {};
    }
    // No heap: ~1,3 MB não cabem na pilha de 1 MB do Windows.
    std::vector<Bucket> buckets(kPaletteBucketCount);
    for (uint32_t key = 0; key < buckets.size(); ++key) {
        buckets[key].key = key;
    }
    for (size_t i = 0; i < pixel_count; ++i) {
        const uint8_t r = rgba[i * 4];
        const uint8_t g = rgba[i * 4 + 1];
        const uint8_t b = rgba[i * 4 + 2];
        const uint8_t a = rgba[i * 4 + 3];
        if (a == 0) {
            continue;   // transparente nao e cor de paleta
        }
        const uint32_t key = (static_cast<uint32_t>(r >> kPaletteDroppedBits) << (2 * kPaletteChannelBits)) |
                             (static_cast<uint32_t>(g >> kPaletteDroppedBits) << kPaletteChannelBits) |
                             static_cast<uint32_t>(b >> kPaletteDroppedBits);
        Bucket& bucket = buckets[key];
        ++bucket.count;
        bucket.sum_r += r;
        bucket.sum_g += g;
        bucket.sum_b += b;
        bucket.sum_a += a;
    }
    std::vector<Bucket> used;
    for (const Bucket& bucket : buckets) {
        if (bucket.count != 0) {
            used.push_back(bucket);
        }
    }
    std::sort(used.begin(), used.end(), [](const Bucket& a, const Bucket& b) {
        if (a.count != b.count) {
            return a.count > b.count;
        }
        return a.key < b.key;
    });
    if (used.size() > max_colors) {
        used.resize(max_colors);
    }
    std::vector<Color32> palette;
    palette.reserve(used.size());
    for (const Bucket& bucket : used) {
        palette.emplace_back(static_cast<uint8_t>(bucket.sum_r / bucket.count),
                             static_cast<uint8_t>(bucket.sum_g / bucket.count),
                             static_cast<uint8_t>(bucket.sum_b / bucket.count),
                             static_cast<uint8_t>(bucket.sum_a / bucket.count));
    }
    return palette;
}

} // namespace Draw
