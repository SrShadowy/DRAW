#pragma once

#include "../tools/sheet_guides.hpp"
#include <cstddef>
#include <cstdint>
#include <ostream>

namespace Draw {

// F41h/F41i — réguas, guias e modelos de margem: apêndice no FIM do settings.bin (depois do da borracha de
// Linework). Só é gravado fora do padrão; leitor antigo ignora bytes extras.
inline constexpr char kSheetGuidesChunkMagic[8] = {'D', 'R', 'A', 'W', 'G', 'D', 'S', '1'};
inline constexpr uint32_t kSheetGuidesChunkVersion = 1;

class UserSettingsGuidesIO {
public:
    static void Write(std::ostream& out, const SheetGuideSettings& settings);
    // false = ausente ou corrompido (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, SheetGuideSettings& out);
    // Bytes do apêndice que começa em `data` (0 se não houver), para achar o seguinte.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
    // Tira modelos sem nome, repetidos, com medida inválida ou acima do teto.
    static void Sanitize(SheetGuideSettings& settings);
};

} // namespace Draw
