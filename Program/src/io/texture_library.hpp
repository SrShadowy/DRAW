#pragma once

#include "../brush/brush_tip.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Draw {

// F40d — biblioteca de texturas compartilhadas: nome, tags e mascara (8 bits, ate 512 px).
// Guardada em <config>/textures, um .drawtexture por textura. Nao muda o documento (I7).
inline constexpr char kTextureFileMagic[16] = "DRAW_TEX_V01";
inline constexpr uint32_t kTextureFileVersion = 1;
inline constexpr char kTextureStoreFolder[] = "textures";
inline constexpr char kTextureFileExtension[] = ".drawtexture";
inline constexpr size_t kTextureFileMaxBytes = 8u << 20;

inline constexpr size_t kTextureAssetMaxCount = 256;
inline constexpr size_t kTextureAssetMaxTags = 16;
inline constexpr size_t kTextureAssetNameMaxChars = 64;
inline constexpr size_t kTextureAssetTagMaxChars = 32;
inline constexpr size_t kTextureAssetIdMaxChars = 64;
inline constexpr int kTextureAssetMaxSide = 512;

struct TextureAsset {
    std::string id;      // estavel; referenciado por BrushPreset::texture_library_id
    std::string name;
    std::vector<std::string> tags;
    std::shared_ptr<BrushTip> mask;   // pode ser nula (asset quebrado/ausente)

    [[nodiscard]] bool HasMask() const noexcept { return mask && mask->Width() > 0 && mask->Height() > 0; }
};

void SanitizeTextureAsset(TextureAsset& asset);
// Nome de arquivo do id (ver library_asset_id.hpp).
[[nodiscard]] std::string TextureAssetFileName(const std::string& id);

[[nodiscard]] bool TextureFileBytes(const TextureAsset& asset, std::vector<uint8_t>& out_bytes);
[[nodiscard]] bool ParseTextureFileBytes(const uint8_t* data, size_t size, TextureAsset& out_asset);
[[nodiscard]] bool SaveTextureFile(const std::string& file_path, const TextureAsset& asset);
[[nodiscard]] bool LoadTextureFile(const std::string& file_path, TextureAsset& out_asset);

// Armazenamento em pasta: le todos os .drawtexture (ordem por nome), pula os quebrados.
[[nodiscard]] std::vector<TextureAsset> LoadTextureStore(const std::string& store_dir);
[[nodiscard]] bool SaveTextureAsset(const std::string& store_dir, const TextureAsset& asset);
[[nodiscard]] bool RemoveTextureAsset(const std::string& store_dir, const std::string& id);

} // namespace Draw
