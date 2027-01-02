#pragma once

#include "user_settings_export_io.hpp"
#include <cstddef>
#include <cstdint>
#include <ostream>

namespace Draw {

// Opções dos formatos de documento na exportação: página e margem do PDF e profundidade do PSD/PSB.
// Apêndice no FIM do settings.bin, depois do das guias. O leitor antigo ignora bytes extras; arquivo sem o
// apêndice lê os valores de fábrica.
inline constexpr char kExportDocumentChunkMagic[8] = {'D', 'R', 'A', 'W', 'E', 'X', 'P', 'D'};
inline constexpr uint32_t kExportDocumentChunkVersion = 1;

class UserSettingsExportDocumentIO {
public:
    // Escreve o apêndice (nada, com os valores de fábrica).
    static void Write(std::ostream& out, const ExportSettings& settings);
    // false = ausente, corrompido ou valor desconhecido (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, ExportSettings& out);
};

} // namespace Draw
