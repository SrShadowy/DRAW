#include "brush_pack.hpp"
#include "brush_file.hpp"
#include "gradient_io.hpp"

#include <zlib.h>
#include <cstring>
#include <fstream>
#include <utility>

namespace Draw {

namespace {

constexpr std::size_t kU32Bytes = sizeof(uint32_t);
constexpr std::size_t kPackHeaderFields = 3;   // versão, pincéis, bytes descomprimidos
constexpr std::size_t kPackHeaderBytes = sizeof(kBrushPackMagic) + kPackHeaderFields * kU32Bytes;

uint32_t ReadU32(const uint8_t* data) noexcept {
    return static_cast<uint32_t>(data[0]) | (static_cast<uint32_t>(data[1]) << 8) |
           (static_cast<uint32_t>(data[2]) << 16) | (static_cast<uint32_t>(data[3]) << 24);
}

void AppendU32(std::vector<uint8_t>& out, uint32_t value) {
    out.push_back(static_cast<uint8_t>(value & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 24) & 0xFFu));
}

// Fluxo descomprimido: { u32 tamanho | .drawbrush } por pincel, máscaras sem compressão.
bool BuildRawStream(const std::vector<BrushPreset>& presets, std::vector<uint8_t>& raw) {
    for (const BrushPreset& preset : presets) {
        std::vector<uint8_t> entry;
        if (!BrushFileBytes(preset, entry, Z_NO_COMPRESSION)) {
            return false;
        }
        AppendU32(raw, static_cast<uint32_t>(entry.size()));
        raw.insert(raw.end(), entry.begin(), entry.end());
        if (raw.size() > kBrushPackMaxRawBytes) {
            return false;
        }
    }
    return true;
}

} // namespace

bool BrushPackBytes(const std::vector<BrushPreset>& presets, std::vector<uint8_t>& out_bytes,
                    const std::vector<GradientPreset>& gradients) {
    if (presets.empty() || presets.size() > kBrushPackMaxBrushes) {
        return false;
    }
    std::vector<uint8_t> raw;
    if (!BuildRawStream(presets, raw)) {
        return false;
    }

    std::vector<uint8_t> bytes(kBrushPackMagic, kBrushPackMagic + sizeof(kBrushPackMagic));
    AppendU32(bytes, kBrushPackVersion);
    AppendU32(bytes, static_cast<uint32_t>(presets.size()));
    AppendU32(bytes, static_cast<uint32_t>(raw.size()));

    const uLong raw_bytes = static_cast<uLong>(raw.size());
    uLongf comp_len = compressBound(raw_bytes);
    bytes.resize(kPackHeaderBytes + comp_len);
    if (compress2(bytes.data() + kPackHeaderBytes, &comp_len, raw.data(), raw_bytes, kBrushPackZlibLevel) != Z_OK) {
        return false;
    }
    bytes.resize(kPackHeaderBytes + comp_len);
    if (!gradients.empty()) {
        GradientLibrary library;
        library.presets = gradients;
        GradientIO::Append(bytes, library);
    }
    out_bytes = std::move(bytes);
    return true;
}

bool SaveBrushPack(const std::string& file_path, const std::vector<BrushPreset>& presets,
                   const std::vector<GradientPreset>& gradients) {
    std::vector<uint8_t> bytes;
    return BrushPackBytes(presets, bytes, gradients) && WriteBrushFileBytes(file_path, bytes);
}

BrushPackReadResult ParseBrushPackBytes(const uint8_t* data, std::size_t size) {
    BrushPackReadResult result;
    if (data == nullptr || size <= kPackHeaderBytes ||
        std::memcmp(data, kBrushPackMagic, sizeof(kBrushPackMagic)) != 0) {
        return result;
    }
    const uint8_t* header = data + sizeof(kBrushPackMagic);
    const uint32_t version = ReadU32(header);
    const uint32_t count = ReadU32(header + kU32Bytes);
    const uint32_t raw_size = ReadU32(header + 2 * kU32Bytes);
    if (version != kBrushPackVersion || count == 0 || count > kBrushPackMaxBrushes || raw_size == 0 ||
        raw_size > kBrushPackMaxRawBytes) {
        return result;
    }

    std::vector<uint8_t> raw(raw_size);
    uLongf out_len = static_cast<uLongf>(raw_size);
    uLong stream_bytes = static_cast<uLong>(size - kPackHeaderBytes);   // na volta, só o que o fluxo ocupa
    const int z_res = uncompress2(raw.data(), &out_len, data + kPackHeaderBytes, &stream_bytes);
    if (z_res != Z_OK || out_len != raw_size) {
        return result;
    }

    std::size_t pos = 0;
    for (uint32_t i = 0; i < count; ++i) {
        if (raw.size() - pos < kU32Bytes) {
            return result;   // fluxo menor que a contagem declarada
        }
        const uint32_t entry_size = ReadU32(raw.data() + pos);
        pos += kU32Bytes;
        if (entry_size > raw.size() - pos) {
            return result;
        }
        BrushPreset preset;
        if (ParseBrushFileBytes(raw.data() + pos, entry_size, preset)) {
            result.presets.push_back(std::move(preset));
        } else {
            ++result.skipped_invalid;
        }
        pos += entry_size;
    }
    result.ok = pos == raw.size();
    if (!result.ok) {
        result.presets.clear();
        return result;
    }
    const std::size_t gradients_at = kPackHeaderBytes + stream_bytes;
    GradientLibrary library;
    if (GradientIO::Read(data + gradients_at, size - gradients_at, library)) {
        result.gradients = std::move(library.presets);
    }
    return result;
}

BrushPackReadResult LoadBrushPack(const std::string& file_path) {
    std::ifstream in(file_path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        return {};
    }
    const std::streamoff size = in.tellg();
    if (size <= 0 || static_cast<std::size_t>(size) > kBrushPackMaxFileBytes) {
        return {};
    }
    std::vector<uint8_t> bytes(static_cast<std::size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return {};
    }
    return ParseBrushPackBytes(bytes.data(), bytes.size());
}

} // namespace Draw
