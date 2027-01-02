#pragma once

#include "layer_export.hpp"
#include "pdf_page.hpp"
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>

namespace Draw {

inline constexpr int kDefaultJpegQualityPercent = 95;
inline constexpr int kMinExportScalePercent = 1;
inline constexpr int kMaxExportScalePercent = 400;
inline constexpr size_t kMaxExportFolderBytes = 4096;

// F42a/F42b/F42f — a última escolha do diálogo de exportação.
struct ExportSettings {
    ExportFormat format = ExportFormat::Png;
    bool transparent = false;    // sem o papel (só vale onde o formato guarda alfa)
    bool per_layer = false;      // um arquivo por camada
    LayerExportScope scope = LayerExportScope::Visible;
    int scale_percent = 100;
    int jpeg_quality = kDefaultJpegQualityPercent;
    std::string folder;          // última pasta, em UTF-8; vazia = nunca exportou
    // Anexo próprio, ver user_settings_export_document_io.hpp.
    PdfPageSize pdf_page = PdfPageSize::Drawing;
    int pdf_margin_mm = 0;
    bool psd_sixteen_bits = false;   // PSD e PSB
    bool operator==(const ExportSettings&) const = default;
};

// Apêndice no FIM do settings.bin, depois do da curva de pressão (F49). Só é gravado fora do
// padrão; um build anterior ignora os bytes extras.
inline constexpr char kExportChunkMagic[8] = {'D', 'R', 'A', 'W', 'E', 'X', 'P', '1'};
inline constexpr uint32_t kExportChunkVersion = 1;
inline constexpr char kExportExtrasMagic[8] = {'D', 'R', 'A', 'W', 'E', 'X', 'P', 'X'};
inline constexpr uint32_t kExportExtrasVersion = 1;

class UserSettingsExportIO {
public:
    static void Write(std::ostream& out, const ExportSettings& settings);
    // false = ausente, de outra versão, CRC errado ou valor fora da faixa (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, ExportSettings& out);
    // Bytes do apêndice que começa em `data` (0 se não for um de exportação inteiro): os favoritos
    // da F34c vêm logo depois.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;

    // F42f: escala, qualidade do JPEG e pasta, num anexo próprio no FIM do arquivo. O de cima continua
    // igual para um build anterior seguir achando os favoritos depois dele.
    static void WriteExtras(std::ostream& out, const ExportSettings& settings);
    static bool ReadExtras(const uint8_t* data, size_t size, ExportSettings& out);
    [[nodiscard]] static size_t ExtrasBytes(const uint8_t* data, size_t size) noexcept;   // os degradês vêm depois
};

} // namespace Draw
