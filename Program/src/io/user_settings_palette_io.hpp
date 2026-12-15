#pragma once

#include "../core/base/types.hpp"
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <vector>

namespace Draw {

// F30 — cores recentes e paleta extraida de imagem. Apendice no FIM do settings.bin, depois
// dos apendices de atalhos/balde/varinha: um build anterior ignora os bytes extras.
inline constexpr char kPaletteChunkMagic[8] = {'D', 'R', 'A', 'W', 'P', 'L', 'T', '1'};
inline constexpr uint32_t kPaletteChunkVersion = 1;
inline constexpr uint32_t kMaxRecentColors = 24;
inline constexpr uint32_t kMaxImagePaletteColors = 64;
inline constexpr uint32_t kDefaultPaletteMaxColors = 16;

struct PaletteData {
    std::vector<Color32> recent_colors;
    std::vector<Color32> image_palette;

    bool operator==(const PaletteData&) const = default;
};

class UserSettingsPaletteIO {
public:
    // Nada e escrito quando as duas listas estao vazias (arquivo identico ao de antes da F30).
    static void Write(std::ostream& out, const PaletteData& palette);
    // Ausente, de outra versao, truncado ou com CRC errado devolve false sem tocar em `out`.
    static bool Read(const uint8_t* data, size_t size, PaletteData& out);
    // Bytes do apendice que comeca em `data` (0 se nao houver), para achar o seguinte.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
    // Trunca as listas aos tetos. Idempotente.
    static void Sanitize(PaletteData& palette) noexcept;
};

// Extracao em C++ puro (G3 = 0): histograma de 5 bits por canal, determinístico por contagem
// decrescente e, em empate, pela chave RGB. pixels e RGBA8888 (4 bytes por pixel).
[[nodiscard]] std::vector<Color32> ExtractPalette(const uint8_t* rgba, size_t pixel_count,
                                                  uint32_t max_colors);

} // namespace Draw
