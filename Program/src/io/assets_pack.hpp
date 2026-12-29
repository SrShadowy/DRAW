#pragma once

#include "../brush/brush_preset.hpp"
#include "palette_library.hpp"
#include "texture_library.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// F40f — pacote da biblioteca (.drawassets): pincéis, texturas e paletas num fluxo zlib só, formato
// irmão do .drawbrushes (que continua igual). Mesmos tetos de bomba zip; entrada ruim é pulada e as
// outras abrem.
//
// Layout (little-endian):
//   magic[16] "DRAW_ASSETS_01" | u32 versão | u32 entradas | u32 bytes descomprimidos | fluxo zlib
//   fluxo: { u8 tipo | u32 tamanho | bytes } × entradas
//     tipo 1 = .drawbrush inteiro; 2 = .drawtexture inteiro; 3 = bloco de uma paleta (DRAW_PAL1)
inline constexpr char kAssetsPackMagic[16] = "DRAW_ASSETS_01";
inline constexpr uint32_t kAssetsPackVersion = 1;
inline constexpr int kAssetsPackZlibLevel = 9;
inline constexpr uint32_t kAssetsPackMaxEntries = 2048;
inline constexpr std::size_t kAssetsPackMaxRawBytes = 256u << 20;   // teto descomprimido
inline constexpr std::size_t kAssetsPackMaxFileBytes = 128u << 20;  // teto do arquivo lido

enum class AssetsPackKind : uint8_t {
    Brush = 1,
    Texture = 2,
    Palette = 3,
};

struct AssetsPack {
    std::vector<BrushPreset> brushes;
    std::vector<TextureAsset> textures;
    std::vector<PaletteAsset> palettes;

    [[nodiscard]] bool Empty() const noexcept {
        return brushes.empty() && textures.empty() && palettes.empty();
    }
};

struct AssetsPackReadResult {
    bool ok = false;
    std::vector<BrushPreset> brushes;
    std::vector<TextureAsset> textures;
    std::vector<PaletteAsset> palettes;
    int skipped_invalid = 0;   // entradas que não abriram ou de tipo desconhecido
};

[[nodiscard]] bool AssetsPackBytes(const AssetsPack& assets, std::vector<uint8_t>& out_bytes);
[[nodiscard]] bool SaveAssetsPack(const std::string& file_path, const AssetsPack& assets);

// Cabeçalho ou fluxo inválido = ok false (listas vazias). Entrada ruim é pulada e as outras abrem.
[[nodiscard]] AssetsPackReadResult ParseAssetsPackBytes(const uint8_t* data, std::size_t size);
[[nodiscard]] AssetsPackReadResult LoadAssetsPack(const std::string& file_path);

} // namespace Draw
