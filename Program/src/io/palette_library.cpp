#include "palette_library.hpp"
#include "atomic_file.hpp"
#include "state_crc32.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>

namespace Draw {

namespace {

constexpr size_t kU32Bytes = sizeof(uint32_t);
constexpr size_t kHeaderBytes = sizeof(kPaletteLibraryChunkMagic) + 3 * kU32Bytes;

void PutU16(std::vector<uint8_t>& out, uint16_t value) {
    out.push_back(static_cast<uint8_t>(value & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xFFu));
}

void PutU32(std::vector<uint8_t>& out, uint32_t value) {
    for (size_t i = 0; i < kU32Bytes; ++i) {
        out.push_back(static_cast<uint8_t>(value >> (8 * i)));
    }
}

uint16_t GetU16(const uint8_t* data) noexcept {
    return static_cast<uint16_t>(data[0] | (static_cast<uint16_t>(data[1]) << 8));
}

uint32_t GetU32(const uint8_t* data) noexcept {
    uint32_t value = 0;
    for (size_t i = 0; i < kU32Bytes; ++i) {
        value |= static_cast<uint32_t>(data[i]) << (8 * i);
    }
    return value;
}

void PutString(std::vector<uint8_t>& out, const std::string& text) {
    PutU16(out, static_cast<uint16_t>(text.size()));
    out.insert(out.end(), text.begin(), text.end());
}

bool GetString(const uint8_t* data, size_t size, size_t& at, std::string& out) {
    if (size - at < 2) {
        return false;
    }
    const size_t len = GetU16(data + at);
    at += 2;
    if (size - at < len) {
        return false;
    }
    out.assign(reinterpret_cast<const char*>(data + at), len);
    at += len;
    return true;
}

void PutPalette(std::vector<uint8_t>& out, const PaletteAsset& palette) {
    PutString(out, palette.id);
    PutString(out, palette.name);
    PutU16(out, static_cast<uint16_t>(palette.tags.size()));
    for (const std::string& tag : palette.tags) {
        PutString(out, tag);
    }
    PutU16(out, static_cast<uint16_t>(palette.colors.size()));
    for (const Color32& c : palette.colors) {
        out.insert(out.end(), {c.r, c.g, c.b, c.a});
    }
}

bool GetPalette(const uint8_t* data, size_t size, size_t& at, PaletteAsset& out) {
    if (!GetString(data, size, at, out.id) || !GetString(data, size, at, out.name) || size - at < 2) {
        return false;
    }
    const size_t tag_count = GetU16(data + at);
    at += 2;
    if (tag_count > kPaletteAssetMaxTags) {
        return false;
    }
    for (size_t i = 0; i < tag_count; ++i) {
        std::string tag;
        if (!GetString(data, size, at, tag)) {
            return false;
        }
        out.tags.push_back(std::move(tag));
    }
    if (size - at < 2) {
        return false;
    }
    const size_t color_count = GetU16(data + at);
    at += 2;
    if (color_count > kPaletteAssetMaxColors || size - at < color_count * 4) {
        return false;
    }
    for (size_t i = 0; i < color_count; ++i, at += 4) {
        out.colors.push_back(Color32(data[at], data[at + 1], data[at + 2], data[at + 3]));
    }
    SanitizePaletteAsset(out);
    return true;
}

void SanitizeTags(std::vector<std::string>& tags) {
    std::vector<std::string> clean;
    for (std::string tag : tags) {
        if (tag.size() > kPaletteAssetTagMaxChars) {
            tag.resize(kPaletteAssetTagMaxChars);
        }
        if (tag.empty() || std::find(clean.begin(), clean.end(), tag) != clean.end()) {
            continue;
        }
        clean.push_back(std::move(tag));
        if (clean.size() >= kPaletteAssetMaxTags) {
            break;
        }
    }
    tags = std::move(clean);
}

} // namespace

void SanitizePaletteAsset(PaletteAsset& palette) {
    if (palette.id.size() > kPaletteAssetIdMaxChars) {
        palette.id.resize(kPaletteAssetIdMaxChars);
    }
    if (palette.name.size() > kPaletteAssetNameMaxChars) {
        palette.name.resize(kPaletteAssetNameMaxChars);
    }
    SanitizeTags(palette.tags);
    if (palette.colors.size() > kPaletteAssetMaxColors) {
        palette.colors.resize(kPaletteAssetMaxColors);
    }
}

void SanitizePaletteLibrary(PaletteLibrary& library) {
    PaletteLibrary clean;
    for (PaletteAsset& palette : library.palettes) {
        SanitizePaletteAsset(palette);
        if (palette.id.empty()) {
            palette.id = UniquePaletteAssetId(clean, "paleta");
        } else if (std::any_of(clean.palettes.begin(), clean.palettes.end(),
                               [&palette](const PaletteAsset& other) { return other.id == palette.id; })) {
            palette.id = UniquePaletteAssetId(clean, palette.id);
        }
        clean.palettes.push_back(std::move(palette));
        if (clean.palettes.size() >= kPaletteAssetMaxCount) {
            break;
        }
    }
    library = std::move(clean);
}

std::string UniquePaletteAssetId(const PaletteLibrary& library, const std::string& seed) {
    std::string base = seed.empty() ? std::string("paleta") : seed;
    if (base.size() > kPaletteAssetIdMaxChars) {
        base.resize(kPaletteAssetIdMaxChars);
    }
    const auto taken = [&library](const std::string& id) {
        return std::any_of(library.palettes.begin(), library.palettes.end(),
                           [&id](const PaletteAsset& palette) { return palette.id == id; });
    };
    if (!taken(base)) {
        return base;
    }
    for (size_t n = 2;; ++n) {
        const std::string suffix = "_" + std::to_string(n);
        std::string prefix = base;
        if (prefix.size() + suffix.size() > kPaletteAssetIdMaxChars) {
            prefix.resize(kPaletteAssetIdMaxChars - suffix.size());
        }
        const std::string candidate = prefix + suffix;
        if (!taken(candidate)) {
            return candidate;
        }
    }
}

int AddPaletteAssets(PaletteLibrary& library, const std::vector<PaletteAsset>& incoming) {
    int added = 0;
    for (PaletteAsset palette : incoming) {
        SanitizePaletteAsset(palette);
        // Repetida é a de mesmo conteúdo. O id vem do nome, e "Minha paleta" todo mundo tem.
        const bool duplicate = std::any_of(library.palettes.begin(), library.palettes.end(),
                                           [&palette](const PaletteAsset& other) {
                                               return other.name == palette.name && other.tags == palette.tags &&
                                                      other.colors == palette.colors;
                                           });
        if (duplicate) {
            continue;
        }
        const std::string& seed = palette.id.empty() ? palette.name : palette.id;
        palette.id = UniquePaletteAssetId(library, seed);
        if (library.palettes.size() >= kPaletteAssetMaxCount) {
            break;
        }
        library.palettes.push_back(std::move(palette));
        ++added;
    }
    return added;
}

void PaletteLibraryIO::Append(std::vector<uint8_t>& out, const PaletteLibrary& library) {
    PaletteLibrary sane = library;
    SanitizePaletteLibrary(sane);
    std::vector<uint8_t> content;
    PutU32(content, static_cast<uint32_t>(sane.palettes.size()));
    for (const PaletteAsset& palette : sane.palettes) {
        PutPalette(content, palette);
    }
    out.insert(out.end(), kPaletteLibraryChunkMagic,
               kPaletteLibraryChunkMagic + sizeof(kPaletteLibraryChunkMagic));
    PutU32(out, kPaletteLibraryChunkVersion);
    PutU32(out, static_cast<uint32_t>(content.size()));
    PutU32(out, ~UpdateCrc32(content.data(), content.size()));
    out.insert(out.end(), content.begin(), content.end());
}

bool PaletteLibraryIO::Read(const uint8_t* data, size_t size, PaletteLibrary& out) {
    if (!data || size < kHeaderBytes ||
        std::memcmp(data, kPaletteLibraryChunkMagic, sizeof(kPaletteLibraryChunkMagic)) != 0) {
        return false;
    }
    const uint8_t* fields = data + sizeof(kPaletteLibraryChunkMagic);
    const size_t content_bytes = GetU32(fields + kU32Bytes);
    if (GetU32(fields) != kPaletteLibraryChunkVersion || content_bytes > size - kHeaderBytes) {
        return false;
    }
    const uint8_t* content = data + kHeaderBytes;
    if (GetU32(fields + 2 * kU32Bytes) != ~UpdateCrc32(content, content_bytes)) {
        return false;
    }
    if (content_bytes < kU32Bytes) {
        return false;
    }
    PaletteLibrary library;
    size_t at = kU32Bytes;
    const size_t count = GetU32(content);
    if (count > kPaletteAssetMaxCount) {
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        PaletteAsset palette;
        if (!GetPalette(content, content_bytes, at, palette)) {
            return false;
        }
        library.palettes.push_back(std::move(palette));
    }
    SanitizePaletteLibrary(library);
    out = std::move(library);
    return true;
}

bool PaletteLibraryIO::Save(const std::string& path, const PaletteLibrary& library) {
    std::vector<uint8_t> bytes;
    Append(bytes, library);
    AtomicFileWriter writer(path);
    if (!writer.IsOpen()) {
        return false;
    }
    writer.Stream().write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!writer.Stream().good()) {
        writer.Abort();
        return false;
    }
    return writer.Commit() == Status::Success;
}

bool PaletteLibraryIO::Load(const std::string& path, PaletteLibrary& out) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        return false;
    }
    const std::streamoff size = in.tellg();
    if (size <= 0 || static_cast<size_t>(size) > kPaletteLibraryMaxFileBytes) {
        return false;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return false;
    }
    return Read(bytes.data(), bytes.size(), out);
}

} // namespace Draw
