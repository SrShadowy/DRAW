#include "reference_library.hpp"
#include "atomic_file.hpp"
#include "library_asset_id.hpp"
#include "../brush/mini_json.hpp"

#include <zlib.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_set>

namespace Draw {

namespace {

constexpr size_t kU32Bytes = sizeof(uint32_t);
constexpr size_t kHeaderBytes = sizeof(kReferenceFileMagic) + 5 * kU32Bytes;
constexpr size_t kRgbaChannels = 4;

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

std::string MetaJson(const ReferenceAsset& asset) {
    std::string id_q;
    std::string name_q;
    std::string path_q;
    MiniJson::AppendEscapedJsonString(id_q, asset.id);
    MiniJson::AppendEscapedJsonString(name_q, asset.name);
    MiniJson::AppendEscapedJsonString(path_q, asset.path);
    return "{\"id\":" + id_q + ",\"name\":" + name_q + ",\"path\":" + path_q +
           ",\"tags\":" + StringArrayJson(asset.tags) + "}";
}

bool ReadMeta(const uint8_t* data, size_t size, ReferenceAsset& out) {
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
    out.path = MiniJson::ReadString(*obj, "path");
    out.tags = MiniJson::ReadStringArray(*obj, "tags");
    return true;
}

} // namespace

void SanitizeReferenceAsset(ReferenceAsset& asset) {
    if (asset.id.size() > kReferenceAssetIdMaxChars) {
        asset.id.resize(kReferenceAssetIdMaxChars);
    }
    if (asset.name.empty()) {
        asset.name = "Referência";
    }
    if (asset.name.size() > kReferenceAssetNameMaxChars) {
        asset.name.resize(kReferenceAssetNameMaxChars);
    }
    if (asset.path.size() > kReferenceAssetPathMaxChars) {
        asset.path.resize(kReferenceAssetPathMaxChars);
    }
    std::vector<std::string> tags;
    for (std::string tag : asset.tags) {
        if (tag.size() > kReferenceAssetTagMaxChars) {
            tag.resize(kReferenceAssetTagMaxChars);
        }
        if (tag.empty() || std::find(tags.begin(), tags.end(), tag) != tags.end()) {
            continue;
        }
        tags.push_back(std::move(tag));
        if (tags.size() >= kReferenceAssetMaxTags) {
            break;
        }
    }
    asset.tags = std::move(tags);
    if (asset.thumb_width < 0 || asset.thumb_height < 0 ||
        asset.thumb_width > kReferenceThumbMaxSide || asset.thumb_height > kReferenceThumbMaxSide ||
        asset.thumbnail_rgba.size() != static_cast<size_t>(asset.thumb_width) *
                                          static_cast<size_t>(asset.thumb_height) * kRgbaChannels) {
        asset.thumb_width = 0;
        asset.thumb_height = 0;
        asset.thumbnail_rgba.clear();
    }
}

std::string ReferenceAssetFileName(const std::string& id) {
    return LibraryAssetFileName(id, kReferenceFileExtension);
}

bool ReferenceFileBytes(const ReferenceAsset& asset, std::vector<uint8_t>& out_bytes) {
    ReferenceAsset sane = asset;
    SanitizeReferenceAsset(sane);
    const size_t raw_bytes = sane.thumbnail_rgba.size();
    std::vector<uint8_t> comp;
    if (raw_bytes > 0) {
        uLongf comp_len = compressBound(static_cast<uLong>(raw_bytes));
        comp.resize(comp_len);
        if (compress2(comp.data(), &comp_len, sane.thumbnail_rgba.data(),
                      static_cast<uLong>(raw_bytes), 6) != Z_OK) {
            return false;
        }
        comp.resize(comp_len);
    }
    const std::string meta = MetaJson(sane);
    out_bytes.clear();
    out_bytes.insert(out_bytes.end(), kReferenceFileMagic,
                     kReferenceFileMagic + sizeof(kReferenceFileMagic));
    PutU32(out_bytes, kReferenceFileVersion);
    PutU32(out_bytes, static_cast<uint32_t>(meta.size()));
    PutU32(out_bytes, static_cast<uint32_t>(sane.thumb_width));
    PutU32(out_bytes, static_cast<uint32_t>(sane.thumb_height));
    PutU32(out_bytes, static_cast<uint32_t>(comp.size()));
    out_bytes.insert(out_bytes.end(), meta.begin(), meta.end());
    out_bytes.insert(out_bytes.end(), comp.begin(), comp.end());
    return out_bytes.size() <= kReferenceFileMaxBytes;
}

bool ParseReferenceFileBytes(const uint8_t* data, size_t size, ReferenceAsset& out_asset) {
    if (!data || size < kHeaderBytes ||
        std::memcmp(data, kReferenceFileMagic, sizeof(kReferenceFileMagic)) != 0) {
        return false;
    }
    const uint8_t* fields = data + sizeof(kReferenceFileMagic);
    if (GetU32(fields) != kReferenceFileVersion) {
        return false;
    }
    const uint32_t meta_len = GetU32(fields + kU32Bytes);
    const uint32_t width = GetU32(fields + 2 * kU32Bytes);
    const uint32_t height = GetU32(fields + 3 * kU32Bytes);
    const uint32_t comp_len = GetU32(fields + 4 * kU32Bytes);
    if (meta_len > size - kHeaderBytes) {
        return false;
    }
    const size_t payload_at = kHeaderBytes + meta_len;
    if (comp_len > size - payload_at) {
        return false;
    }
    if (width > kReferenceThumbMaxSide || height > kReferenceThumbMaxSide) {
        return false;
    }
    const size_t expected_raw = static_cast<size_t>(width) * static_cast<size_t>(height) * kRgbaChannels;
    if ((width == 0) != (height == 0)) {
        return false;
    }
    if (expected_raw == 0 && comp_len != 0) {
        return false;
    }
    ReferenceAsset asset;
    if (!ReadMeta(data + kHeaderBytes, meta_len, asset)) {
        return false;
    }
    asset.thumb_width = static_cast<int>(width);
    asset.thumb_height = static_cast<int>(height);
    if (expected_raw > 0) {
        asset.thumbnail_rgba.resize(expected_raw);
        uLongf out_len = static_cast<uLongf>(expected_raw);
        if (uncompress(asset.thumbnail_rgba.data(), &out_len, data + payload_at, comp_len) != Z_OK ||
            out_len != expected_raw) {
            return false;
        }
    }
    SanitizeReferenceAsset(asset);
    if (asset.id.empty()) {
        asset.id = "referencia";
    }
    out_asset = std::move(asset);
    return true;
}

bool SaveReferenceFile(const std::string& file_path, const ReferenceAsset& asset) {
    std::vector<uint8_t> bytes;
    if (!ReferenceFileBytes(asset, bytes)) {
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

bool LoadReferenceFile(const std::string& file_path, ReferenceAsset& out_asset) {
    std::ifstream in(file_path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        return false;
    }
    const std::streamoff size = in.tellg();
    if (size <= 0 || static_cast<size_t>(size) > kReferenceFileMaxBytes) {
        return false;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return false;
    }
    return ParseReferenceFileBytes(bytes.data(), bytes.size(), out_asset);
}

std::string ReferenceLibraryStoreDirectory(const std::string& references_dir) {
    return (std::filesystem::path(references_dir) / kReferenceLibraryFolder).string();
}

std::vector<ReferenceAsset> LoadReferenceStore(const std::string& references_dir) {
    const std::string store_dir = ReferenceLibraryStoreDirectory(references_dir);
    std::vector<ReferenceAsset> out;
    std::error_code ec;
    if (!std::filesystem::is_directory(store_dir, ec)) {
        return out;
    }
    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(store_dir, ec)) {
        if (entry.is_regular_file(ec) &&
            entry.path().extension() == kReferenceFileExtension) {
            names.push_back(entry.path().filename().string());
        }
    }
    std::sort(names.begin(), names.end());
    std::unordered_set<std::string> seen_ids;
    for (const std::string& name : names) {
        ReferenceAsset asset;
        if (!LoadReferenceFile((std::filesystem::path(store_dir) / name).string(), asset)) {
            continue;
        }
        if (asset.id.empty() || seen_ids.contains(asset.id) || out.size() >= kReferenceAssetMaxCount) {
            continue;
        }
        seen_ids.insert(asset.id);
        out.push_back(std::move(asset));
    }
    return out;
}

bool SaveReferenceAsset(const std::string& references_dir, const ReferenceAsset& asset) {
    ReferenceAsset sane = asset;
    SanitizeReferenceAsset(sane);
    if (sane.id.empty()) {
        return false;
    }
    const std::string store_dir = ReferenceLibraryStoreDirectory(references_dir);
    std::error_code ec;
    std::filesystem::create_directories(store_dir, ec);
    if (ec) {
        return false;
    }
    return SaveReferenceFile((std::filesystem::path(store_dir) / ReferenceAssetFileName(sane.id)).string(),
                             sane);
}

bool RemoveReferenceAsset(const std::string& references_dir, const std::string& id) {
    const std::string store_dir = ReferenceLibraryStoreDirectory(references_dir);
    std::error_code ec;
    if (!std::filesystem::is_directory(store_dir, ec)) {
        return false;
    }
    const std::string wanted = ReferenceAssetFileName(id);
    for (const auto& entry : std::filesystem::directory_iterator(store_dir, ec)) {
        if (entry.is_regular_file(ec) && entry.path().extension() == kReferenceFileExtension &&
            entry.path().filename().string() == wanted) {
            std::error_code rm_ec;
            return std::filesystem::remove(entry.path(), rm_ec);
        }
    }
    return false;
}

} // namespace Draw
