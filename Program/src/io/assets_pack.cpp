#include "assets_pack.hpp"
#include "atomic_file.hpp"
#include "brush_file.hpp"

#include <zlib.h>
#include <cstring>
#include <fstream>
#include <utility>

namespace Draw {

namespace {

constexpr std::size_t kU32Bytes = sizeof(uint32_t);
constexpr std::size_t kPackHeaderFields = 3;   // versão, entradas, bytes descomprimidos
constexpr std::size_t kPackHeaderBytes = sizeof(kAssetsPackMagic) + kPackHeaderFields * kU32Bytes;
constexpr std::size_t kEntryHeaderBytes = 1 + kU32Bytes;   // tipo + tamanho

void AppendU32(std::vector<uint8_t>& out, uint32_t value) {
    for (std::size_t i = 0; i < kU32Bytes; ++i) {
        out.push_back(static_cast<uint8_t>((value >> (8 * i)) & 0xFFu));
    }
}

uint32_t ReadU32(const uint8_t* data) noexcept {
    uint32_t value = 0;
    for (std::size_t i = 0; i < kU32Bytes; ++i) {
        value |= static_cast<uint32_t>(data[i]) << (8 * i);
    }
    return value;
}

bool AppendEntry(std::vector<uint8_t>& raw, AssetsPackKind kind, const std::vector<uint8_t>& body,
                 std::size_t& count) {
    if (body.empty() || body.size() > kAssetsPackMaxRawBytes ||
        raw.size() + kEntryHeaderBytes + body.size() > kAssetsPackMaxRawBytes) {
        return false;
    }
    raw.push_back(static_cast<uint8_t>(kind));
    AppendU32(raw, static_cast<uint32_t>(body.size()));
    raw.insert(raw.end(), body.begin(), body.end());
    ++count;
    return true;
}

bool BuildRawStream(const AssetsPack& assets, std::vector<uint8_t>& raw, std::size_t& count) {
    for (const BrushPreset& preset : assets.brushes) {
        std::vector<uint8_t> body;
        if (!BrushFileBytes(preset, body, Z_NO_COMPRESSION)) {
            return false;
        }
        if (!AppendEntry(raw, AssetsPackKind::Brush, body, count)) {
            return false;
        }
    }
    for (const TextureAsset& texture : assets.textures) {
        std::vector<uint8_t> body;
        if (!TextureFileBytes(texture, body) || !AppendEntry(raw, AssetsPackKind::Texture, body, count)) {
            return false;
        }
    }
    for (const PaletteAsset& palette : assets.palettes) {
        PaletteLibrary single;
        single.palettes.push_back(palette);
        std::vector<uint8_t> body;
        PaletteLibraryIO::Append(body, single);
        if (!AppendEntry(raw, AssetsPackKind::Palette, body, count)) {
            return false;
        }
    }
    return count > 0 && count <= kAssetsPackMaxEntries;
}

} // namespace

bool AssetsPackBytes(const AssetsPack& assets, std::vector<uint8_t>& out_bytes) {
    if (assets.Empty()) {
        return false;
    }
    std::vector<uint8_t> raw;
    std::size_t count = 0;
    if (!BuildRawStream(assets, raw, count)) {
        return false;
    }

    std::vector<uint8_t> bytes(kAssetsPackMagic, kAssetsPackMagic + sizeof(kAssetsPackMagic));
    AppendU32(bytes, kAssetsPackVersion);
    AppendU32(bytes, static_cast<uint32_t>(count));
    AppendU32(bytes, static_cast<uint32_t>(raw.size()));

    const uLong raw_bytes = static_cast<uLong>(raw.size());
    uLongf comp_len = compressBound(raw_bytes);
    bytes.resize(kPackHeaderBytes + comp_len);
    if (compress2(bytes.data() + kPackHeaderBytes, &comp_len, raw.data(), raw_bytes,
                  kAssetsPackZlibLevel) != Z_OK) {
        return false;
    }
    bytes.resize(kPackHeaderBytes + comp_len);
    out_bytes = std::move(bytes);
    return true;
}

bool SaveAssetsPack(const std::string& file_path, const AssetsPack& assets) {
    std::vector<uint8_t> bytes;
    if (!AssetsPackBytes(assets, bytes)) {
        return false;
    }
    AtomicFileWriter writer(file_path);
    if (!writer.IsOpen()) {
        return false;
    }
    writer.Stream().write(reinterpret_cast<const char*>(bytes.data()),
                          static_cast<std::streamsize>(bytes.size()));
    if (!writer.Stream().good()) {
        writer.Abort();
        return false;
    }
    return writer.Commit() == Status::Success;
}

AssetsPackReadResult ParseAssetsPackBytes(const uint8_t* data, std::size_t size) {
    AssetsPackReadResult result;
    if (data == nullptr || size <= kPackHeaderBytes ||
        std::memcmp(data, kAssetsPackMagic, sizeof(kAssetsPackMagic)) != 0) {
        return result;
    }
    const uint8_t* header = data + sizeof(kAssetsPackMagic);
    const uint32_t version = ReadU32(header);
    const uint32_t count = ReadU32(header + kU32Bytes);
    const uint32_t raw_size = ReadU32(header + 2 * kU32Bytes);
    if (version != kAssetsPackVersion || count == 0 || count > kAssetsPackMaxEntries ||
        raw_size == 0 || raw_size > kAssetsPackMaxRawBytes) {
        return result;
    }

    std::vector<uint8_t> raw(raw_size);
    uLongf out_len = static_cast<uLongf>(raw_size);
    const uLong stream_bytes = static_cast<uLong>(size - kPackHeaderBytes);
    if (uncompress(raw.data(), &out_len, data + kPackHeaderBytes, stream_bytes) != Z_OK ||
        out_len != raw_size) {
        return result;
    }

    std::size_t pos = 0;
    for (uint32_t i = 0; i < count; ++i) {
        if (raw.size() - pos < kEntryHeaderBytes) {
            return AssetsPackReadResult{};
        }
        const uint8_t kind = raw[pos];
        const uint32_t entry_size = ReadU32(raw.data() + pos + 1);
        pos += kEntryHeaderBytes;
        if (entry_size > raw.size() - pos) {
            return AssetsPackReadResult{};
        }
        const uint8_t* body = raw.data() + pos;
        bool accepted = false;
        if (kind == static_cast<uint8_t>(AssetsPackKind::Brush)) {
            BrushPreset preset;
            if (ParseBrushFileBytes(body, entry_size, preset)) {
                result.brushes.push_back(std::move(preset));
                accepted = true;
            }
        } else if (kind == static_cast<uint8_t>(AssetsPackKind::Texture)) {
            TextureAsset texture;
            if (ParseTextureFileBytes(body, entry_size, texture)) {
                result.textures.push_back(std::move(texture));
                accepted = true;
            }
        } else if (kind == static_cast<uint8_t>(AssetsPackKind::Palette)) {
            PaletteLibrary library;
            if (PaletteLibraryIO::Read(body, entry_size, library) && !library.palettes.empty()) {
                for (PaletteAsset& palette : library.palettes) {
                    result.palettes.push_back(std::move(palette));
                }
                accepted = true;
            }
        }
        if (!accepted) {
            ++result.skipped_invalid;
        }
        pos += entry_size;
    }
    if (pos != raw.size()) {
        return AssetsPackReadResult{};
    }
    result.ok = true;
    return result;
}

AssetsPackReadResult LoadAssetsPack(const std::string& file_path) {
    std::ifstream in(file_path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        return {};
    }
    const std::streamoff size = in.tellg();
    if (size <= 0 || static_cast<std::size_t>(size) > kAssetsPackMaxFileBytes) {
        return {};
    }
    std::vector<uint8_t> bytes(static_cast<std::size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return {};
    }
    return ParseAssetsPackBytes(bytes.data(), bytes.size());
}

} // namespace Draw
