#pragma once

#include "../core/base/types.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// F40d — paletas nomeadas da biblioteca (criar, renomear, tags, importar/exportar). Ficam em
// preferencias/configuracao, nunca no documento (I7). O formato de bloco abaixo serve ao
// palettes.bin e ao pacote .drawassets.
inline constexpr size_t kPaletteAssetMaxCount = 128;
inline constexpr size_t kPaletteAssetMaxColors = 64;
inline constexpr size_t kPaletteAssetMaxTags = 16;
inline constexpr size_t kPaletteAssetNameMaxChars = 64;
inline constexpr size_t kPaletteAssetTagMaxChars = 32;
inline constexpr size_t kPaletteAssetIdMaxChars = 64;

struct PaletteAsset {
    std::string id;      // estavel; nome do arquivo/fluxo
    std::string name;
    std::vector<std::string> tags;
    std::vector<Color32> colors;

    bool operator==(const PaletteAsset&) const = default;
};

struct PaletteLibrary {
    std::vector<PaletteAsset> palettes;

    bool operator==(const PaletteLibrary&) const = default;
};

void SanitizePaletteAsset(PaletteAsset& palette);
void SanitizePaletteLibrary(PaletteLibrary& library);

// Id livre derivado de `seed` ("paleta", "paleta_2", ...).
[[nodiscard]] std::string UniquePaletteAssetId(const PaletteLibrary& library, const std::string& seed);
// Junta paletas novas na ordem recebida; a de mesmo conteudo e pulada, id repetido ou vazio ganha um livre. Devolve quantas entraram.
int AddPaletteAssets(PaletteLibrary& library, const std::vector<PaletteAsset>& incoming);

// Bloco de paletas nomeadas (little-endian): magic[8] | u32 versao | u32 bytes do conteudo | u32 ~CRC
// conteudo: u32 quantas | { u16 id | u16 nome | u16 tags{each u16+bytes} | u16 cores{u8 r,g,b,a} }
inline constexpr char kPaletteLibraryChunkMagic[8] = {'D', 'R', 'A', 'W', 'P', 'A', 'L', '1'};
inline constexpr uint32_t kPaletteLibraryChunkVersion = 1;

inline constexpr size_t kPaletteLibraryMaxFileBytes = 256u * 1024u;   // a biblioteca cheia da ~113 KiB

class PaletteLibraryIO {
public:
    static void Append(std::vector<uint8_t>& out, const PaletteLibrary& library);
    // Ausente, de outra versao, truncado ou com CRC errado = false, sem tocar em `out`.
    [[nodiscard]] static bool Read(const uint8_t* data, size_t size, PaletteLibrary& out);
    // O arquivo das paletas da pessoa (um bloco só), ao lado do settings.bin. Fora dele porque o
    // settings.bin tem teto de 64 KiB: a biblioteca cheia passaria dele e nenhuma preferência abriria.
    [[nodiscard]] static bool Save(const std::string& path, const PaletteLibrary& library);
    [[nodiscard]] static bool Load(const std::string& path, PaletteLibrary& out);
};

} // namespace Draw
