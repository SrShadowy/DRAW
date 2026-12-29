#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// F40e — biblioteca de imagens de referencia: guarda o caminho original + nome, tags e miniatura
// RGBA (ate 256 px). Fica em <config>/references/library, nunca no documento nem no board (I7).
inline constexpr char kReferenceFileMagic[16] = "DRAW_REF_V01";
inline constexpr uint32_t kReferenceFileVersion = 1;
inline constexpr char kReferenceLibraryFolder[] = "library";
inline constexpr char kReferenceFileExtension[] = ".drawreference";
inline constexpr size_t kReferenceFileMaxBytes = 2u << 20;

inline constexpr size_t kReferenceAssetMaxCount = 512;
inline constexpr size_t kReferenceAssetMaxTags = 16;
inline constexpr size_t kReferenceAssetNameMaxChars = 64;
inline constexpr size_t kReferenceAssetTagMaxChars = 32;
inline constexpr size_t kReferenceAssetIdMaxChars = 64;
inline constexpr size_t kReferenceAssetPathMaxChars = 1024;
inline constexpr int kReferenceThumbMaxSide = 256;

struct ReferenceAsset {
    std::string id;      // estavel; nome do arquivo na pasta
    std::string name;
    std::vector<std::string> tags;
    std::string path;    // caminho original no disco (pode sumir depois)
    int thumb_width = 0;
    int thumb_height = 0;
    std::vector<uint8_t> thumbnail_rgba;

    [[nodiscard]] bool HasThumbnail() const noexcept {
        return thumb_width > 0 && thumb_height > 0 &&
               thumbnail_rgba.size() == static_cast<size_t>(thumb_width) *
                                             static_cast<size_t>(thumb_height) * 4;
    }
};

void SanitizeReferenceAsset(ReferenceAsset& asset);
[[nodiscard]] std::string ReferenceAssetFileName(const std::string& id);

[[nodiscard]] bool ReferenceFileBytes(const ReferenceAsset& asset, std::vector<uint8_t>& out_bytes);
[[nodiscard]] bool ParseReferenceFileBytes(const uint8_t* data, size_t size, ReferenceAsset& out_asset);
[[nodiscard]] bool SaveReferenceFile(const std::string& file_path, const ReferenceAsset& asset);
[[nodiscard]] bool LoadReferenceFile(const std::string& file_path, ReferenceAsset& out_asset);

// Pasta da biblioteca: <references_dir>/library. Le todos os .drawreference em ordem de arquivo,
// pulando os quebrados e ids repetidos.
[[nodiscard]] std::string ReferenceLibraryStoreDirectory(const std::string& references_dir);
[[nodiscard]] std::vector<ReferenceAsset> LoadReferenceStore(const std::string& references_dir);
[[nodiscard]] bool SaveReferenceAsset(const std::string& references_dir, const ReferenceAsset& asset);
[[nodiscard]] bool RemoveReferenceAsset(const std::string& references_dir, const std::string& id);

} // namespace Draw
