#include "texture_library.hpp"
#include "atomic_file.hpp"
#include "library_asset_id.hpp"
#include "../brush/mini_json.hpp"

#include <zlib.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace Draw {

namespace {

constexpr size_t kHeaderBytes = sizeof(kTextureFileMagic) + 6 * sizeof(uint32_t);

void PutU32(std::vector<uint8_t>& out, uint32_t value) {
    for (size_t i = 0; i < sizeof(uint32_t); ++i) {
        out.push_back(static_cast<uint8_t>(value >> (8 * i)));
    }
}

uint32_t GetU32(const uint8_t* data) noexcept {
    uint32_t value = 0;
    for (size_t i = 0; i < sizeof(uint32_t); ++i) {
        value |= static_cast<uint32_t>(data[i]) << (8 * i);
    }
    return value;
}

std::string StringArrayJson(const std::vector<std::string>& values) {
    std::string out = "[";
    for (size_t i = 0; i < values.size(); ++i) {
        if (i > 0) {
            out += ", ";
        }
        MiniJson::AppendEscapedJsonString(out, values[i]);
    }
    return out + "]";
}

std::string MetaJson(const TextureAsset& asset) {
    std::string id_q;
    std::string name_q;
    MiniJson::AppendEscapedJsonString(id_q, asset.id);
    MiniJson::AppendEscapedJsonString(name_q, asset.name);
    return "{\"id\":" + id_q + ",\"name\":" + name_q + ",\"tags\":" + StringArrayJson(asset.tags) + "}";
}

bool ReadMeta(const uint8_t* data, size_t size, TextureAsset& out) {
    MiniJson::JsonValue root;
    if (!MiniJson::ParseJson(std::string(reinterpret_cast<const char*>(data), size), root)) {
        return false;
    }
    const auto* obj = std::get_if<MiniJson::JsonObject>(&root.data);
    if (!obj) {
        return false;
    }
    out.id = MiniJson::ReadString(*obj, "id");
    out.name = MiniJson::ReadString(*obj, "name");
    out.tags = MiniJson::ReadStringArray(*obj, "tags");
    return true;
}

} // namespace

void SanitizeTextureAsset(TextureAsset& asset) {
    if (asset.id.size() > kTextureAssetIdMaxChars) {
        asset.id.resize(kTextureAssetIdMaxChars);
    }
    if (asset.name.empty()) {
        asset.name = "Textura";
    }
    if (asset.name.size() > kTextureAssetNameMaxChars) {
        asset.name.resize(kTextureAssetNameMaxChars);
    }
    std::vector<std::string> tags;
    for (std::string tag : asset.tags) {
        if (tag.size() > kTextureAssetTagMaxChars) {
            tag.resize(kTextureAssetTagMaxChars);
        }
        if (tag.empty() || std::find(tags.begin(), tags.end(), tag) != tags.end()) {
            continue;
        }
        tags.push_back(std::move(tag));
        if (tags.size() >= kTextureAssetMaxTags) {
            break;
        }
    }
    asset.tags = std::move(tags);
    if (asset.mask && (asset.mask->Width() > kTextureAssetMaxSide ||
                       asset.mask->Height() > kTextureAssetMaxSide)) {
        asset.mask.reset();
    }
}

std::string TextureAssetFileName(const std::string& id) {
    return LibraryAssetFileName(id, kTextureFileExtension);
}

bool TextureFileBytes(const TextureAsset& asset, std::vector<uint8_t>& out_bytes) {
    TextureAsset sane = asset;
    SanitizeTextureAsset(sane);
    if (!sane.HasMask()) {
        return false;
    }
    const int width = sane.mask->Width();
    const int height = sane.mask->Height();
    const std::vector<uint8_t>& mask = sane.mask->Mask();
    const size_t raw_bytes = static_cast<size_t>(width) * static_cast<size_t>(height);
    if (mask.size() != raw_bytes || raw_bytes > kTextureFileMaxBytes) {
        return false;
    }
    const std::string meta = MetaJson(sane);
    uLongf comp_len = compressBound(static_cast<uLong>(raw_bytes));
    std::vector<uint8_t> comp(comp_len);
    if (compress2(comp.data(), &comp_len, mask.data(), static_cast<uLong>(raw_bytes), 6) != Z_OK) {
        return false;
    }
    comp.resize(comp_len);
    out_bytes.clear();
    out_bytes.insert(out_bytes.end(), kTextureFileMagic, kTextureFileMagic + sizeof(kTextureFileMagic));
    PutU32(out_bytes, kTextureFileVersion);
    PutU32(out_bytes, static_cast<uint32_t>(meta.size()));
    PutU32(out_bytes, static_cast<uint32_t>(width));
    PutU32(out_bytes, static_cast<uint32_t>(height));
    PutU32(out_bytes, static_cast<uint32_t>(raw_bytes));
    PutU32(out_bytes, static_cast<uint32_t>(comp.size()));
    out_bytes.insert(out_bytes.end(), meta.begin(), meta.end());
    out_bytes.insert(out_bytes.end(), comp.begin(), comp.end());
    return out_bytes.size() <= kTextureFileMaxBytes;
}

bool ParseTextureFileBytes(const uint8_t* data, size_t size, TextureAsset& out_asset) {
    if (!data || size < kHeaderBytes ||
        std::memcmp(data, kTextureFileMagic, sizeof(kTextureFileMagic)) != 0) {
        return false;
    }
    const uint8_t* fields = data + sizeof(kTextureFileMagic);
    if (GetU32(fields) != kTextureFileVersion) {
        return false;
    }
    const uint32_t meta_len = GetU32(fields + sizeof(uint32_t));
    const uint32_t width = GetU32(fields + 2 * sizeof(uint32_t));
    const uint32_t height = GetU32(fields + 3 * sizeof(uint32_t));
    const uint32_t raw_len = GetU32(fields + 4 * sizeof(uint32_t));
    const uint32_t comp_len = GetU32(fields + 5 * sizeof(uint32_t));
    if (meta_len > size - kHeaderBytes) {
        return false;
    }
    const size_t payload_at = kHeaderBytes + meta_len;
    if (comp_len > size - payload_at || width == 0 || height == 0 ||
        width > kTextureAssetMaxSide || height > kTextureAssetMaxSide) {
        return false;
    }
    const size_t expected_raw = static_cast<size_t>(width) * static_cast<size_t>(height);
    if (raw_len != expected_raw || expected_raw > kTextureFileMaxBytes) {
        return false;
    }
    TextureAsset asset;
    if (!ReadMeta(data + kHeaderBytes, meta_len, asset)) {
        return false;
    }
    std::vector<uint8_t> mask(expected_raw);
    uLongf out_len = static_cast<uLongf>(expected_raw);
    if (uncompress(mask.data(), &out_len, data + payload_at, comp_len) != Z_OK ||
        out_len != expected_raw) {
        return false;
    }
    SanitizeTextureAsset(asset);
    if (asset.id.empty()) {
        asset.id = "textura";
    }
    asset.mask = BrushTip::FromMask(static_cast<int>(width), static_cast<int>(height),
                                    std::move(mask), asset.name);
    out_asset = std::move(asset);
    return true;
}

bool SaveTextureFile(const std::string& file_path, const TextureAsset& asset) {
    std::vector<uint8_t> bytes;
    if (!TextureFileBytes(asset, bytes)) {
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

bool LoadTextureFile(const std::string& file_path, TextureAsset& out_asset) {
    std::ifstream in(file_path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        return false;
    }
    const std::streamoff size = in.tellg();
    if (size <= 0 || static_cast<size_t>(size) > kTextureFileMaxBytes) {
        return false;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return false;
    }
    return ParseTextureFileBytes(bytes.data(), bytes.size(), out_asset);
}

std::vector<TextureAsset> LoadTextureStore(const std::string& store_dir) {
    std::vector<TextureAsset> out;
    std::error_code ec;
    if (!std::filesystem::is_directory(store_dir, ec)) {
        return out;
    }
    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(store_dir, ec)) {
        if (entry.is_regular_file(ec) &&
            entry.path().extension() == kTextureFileExtension) {
            names.push_back(entry.path().filename().string());
        }
    }
    std::sort(names.begin(), names.end());
    std::unordered_set<std::string> seen_ids;
    for (const std::string& name : names) {
        TextureAsset asset;
        if (!LoadTextureFile((std::filesystem::path(store_dir) / name).string(), asset)) {
            continue;
        }
        if (asset.id.empty() || seen_ids.contains(asset.id) || out.size() >= kTextureAssetMaxCount) {
            continue;
        }
        seen_ids.insert(asset.id);
        out.push_back(std::move(asset));
    }
    return out;
}

bool SaveTextureAsset(const std::string& store_dir, const TextureAsset& asset) {
    TextureAsset sane = asset;
    SanitizeTextureAsset(sane);
    if (sane.id.empty() || !sane.HasMask()) {
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(store_dir, ec);
    if (ec) {
        return false;
    }
    return SaveTextureFile((std::filesystem::path(store_dir) / TextureAssetFileName(sane.id)).string(), sane);
}

bool RemoveTextureAsset(const std::string& store_dir, const std::string& id) {
    std::error_code ec;
    if (!std::filesystem::is_directory(store_dir, ec)) {
        return false;
    }
    const std::string wanted = TextureAssetFileName(id);
    for (const auto& entry : std::filesystem::directory_iterator(store_dir, ec)) {
        if (entry.is_regular_file(ec) && entry.path().extension() == kTextureFileExtension &&
            entry.path().filename().string() == wanted) {
            std::error_code rm_ec;
            return std::filesystem::remove(entry.path(), rm_ec);
        }
    }
    return false;
}

} // namespace Draw
