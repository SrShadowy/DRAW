#include "gradient_io.hpp"
#include "state_crc32.hpp"

#include <cstring>

namespace Draw {

namespace {

constexpr size_t kU32Bytes = sizeof(uint32_t);
constexpr size_t kHeaderBytes = sizeof(kGradientChunkMagic) + 3 * kU32Bytes;
constexpr size_t kStopBytes = 7;

void PutU32(std::vector<uint8_t>& out, uint32_t value) {
    for (size_t i = 0; i < kU32Bytes; ++i) {
        out.push_back(static_cast<uint8_t>(value >> (8 * i)));
    }
}

uint32_t GetU32(const uint8_t* data) noexcept {
    uint32_t value = 0;
    for (size_t i = 0; i < kU32Bytes; ++i) {
        value |= static_cast<uint32_t>(data[i]) << (8 * i);
    }
    return value;
}

void PutPreset(std::vector<uint8_t>& out, const GradientPreset& preset) {
    out.push_back(static_cast<uint8_t>(preset.name.size()));
    out.insert(out.end(), preset.name.begin(), preset.name.end());
    out.push_back(static_cast<uint8_t>(preset.stops.size()));
    for (const GradientStop& stop : preset.stops) {
        out.push_back(static_cast<uint8_t>(stop.position));
        out.push_back(static_cast<uint8_t>(stop.position >> 8));
        out.push_back(static_cast<uint8_t>(stop.source));
        out.insert(out.end(), {stop.color.r, stop.color.g, stop.color.b, stop.opacity});
    }
}

// Lê um degradê a partir de `at` e avança. false = acabaram os bytes ou o degradê não serve.
bool GetPreset(const uint8_t* data, size_t size, size_t& at, GradientPreset& out) {
    if (at >= size) {
        return false;
    }
    const size_t name_bytes = data[at++];
    if (size - at < name_bytes + 1) {
        return false;
    }
    out.name.assign(reinterpret_cast<const char*>(data + at), name_bytes);
    at += name_bytes;
    const size_t stops = data[at++];
    if (size - at < stops * kStopBytes) {
        return false;
    }
    for (size_t i = 0; i < stops; ++i, at += kStopBytes) {
        const uint8_t* raw = data + at;
        GradientStop stop;
        stop.position = static_cast<uint16_t>(raw[0] | (raw[1] << 8));
        stop.source = static_cast<GradientColorSource>(raw[2]);
        stop.color = Color32(raw[3], raw[4], raw[5]);
        stop.opacity = raw[6];
        out.stops.push_back(stop);
    }
    return SanitizeGradient(out);
}

} // namespace

void GradientIO::Append(std::vector<uint8_t>& out, const GradientLibrary& library) {
    GradientLibrary sane = library;
    SanitizeGradients(sane);
    std::vector<uint8_t> content;
    PutPreset(content, sane.active);
    content.push_back(static_cast<uint8_t>(sane.presets.size()));
    for (const GradientPreset& preset : sane.presets) {
        PutPreset(content, preset);
    }
    content.push_back(static_cast<uint8_t>(sane.type));
    out.insert(out.end(), kGradientChunkMagic, kGradientChunkMagic + sizeof(kGradientChunkMagic));
    PutU32(out, kGradientChunkVersion);
    PutU32(out, static_cast<uint32_t>(content.size()));
    PutU32(out, ~UpdateCrc32(content.data(), content.size()));
    out.insert(out.end(), content.begin(), content.end());
}

size_t GradientIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < kHeaderBytes || std::memcmp(data, kGradientChunkMagic, sizeof(kGradientChunkMagic)) != 0) {
        return 0;
    }
    const size_t content_bytes = GetU32(data + sizeof(kGradientChunkMagic) + kU32Bytes);
    return content_bytes > size - kHeaderBytes ? 0 : kHeaderBytes + content_bytes;
}

bool GradientIO::Read(const uint8_t* data, size_t size, GradientLibrary& out) {
    if (!data || size < kHeaderBytes || std::memcmp(data, kGradientChunkMagic, sizeof(kGradientChunkMagic)) != 0) {
        return false;
    }
    const uint8_t* fields = data + sizeof(kGradientChunkMagic);
    const size_t content_bytes = GetU32(fields + kU32Bytes);
    if (GetU32(fields) != kGradientChunkVersion || content_bytes > size - kHeaderBytes) {
        return false;
    }
    const uint8_t* content = data + kHeaderBytes;
    if (GetU32(fields + 2 * kU32Bytes) != ~UpdateCrc32(content, content_bytes)) {
        return false;
    }
    GradientLibrary library;
    library.active = {};
    size_t at = 0;
    if (!GetPreset(content, content_bytes, at, library.active) || at >= content_bytes) {
        return false;
    }
    const size_t count = content[at++];
    for (size_t i = 0; i < count; ++i) {
        GradientPreset preset;
        if (!GetPreset(content, content_bytes, at, preset)) {
            return false;
        }
        library.presets.push_back(std::move(preset));
    }
    if (at < content_bytes && content[at] <= static_cast<uint8_t>(kMaxGradientType)) {
        library.type = static_cast<GradientType>(content[at]);
    }
    SanitizeGradients(library);
    out = std::move(library);
    return true;
}

} // namespace Draw
