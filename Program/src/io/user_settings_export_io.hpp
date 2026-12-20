#pragma once

#include "layer_export.hpp"
#include <cstddef>
#include <cstdint>
#include <ostream>

namespace Draw {

// F42a/F42b — a última escolha do diálogo de exportação.
struct ExportSettings {
    ExportFormat format = ExportFormat::Png;
    bool transparent = false;    // sem o papel (só vale onde o formato guarda alfa)
    bool per_layer = false;      // um arquivo por camada
    LayerExportScope scope = LayerExportScope::Visible;
    bool operator==(const ExportSettings&) const = default;
};

// Apêndice no FIM do settings.bin, depois do da curva de pressão (F49). Só é gravado fora do
// padrão; um build anterior ignora os bytes extras.
inline constexpr char kExportChunkMagic[8] = {'D', 'R', 'A', 'W', 'E', 'X', 'P', '1'};
inline constexpr uint32_t kExportChunkVersion = 1;

class UserSettingsExportIO {
public:
    static void Write(std::ostream& out, const ExportSettings& settings);
    // false = ausente, de outra versão, CRC errado ou valor fora da faixa (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, ExportSettings& out);
    // Bytes do apêndice que começa em `data` (0 se não for um de exportação inteiro): os favoritos
    // da F34c vêm logo depois.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
};

} // namespace Draw
