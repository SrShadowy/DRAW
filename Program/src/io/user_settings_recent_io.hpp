#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

namespace Draw {

// F50 — arquivos abertos por último ("Abrir recente"). Apêndice no FIM do settings.bin, depois do
// do seletor de cor (F43): um build anterior ignora os bytes extras; sem o apêndice, a lista é vazia.
inline constexpr char kRecentChunkMagic[8] = {'D', 'R', 'A', 'W', 'R', 'E', 'C', '1'};
// F40b: pincéis usados por último (ids), no mesmo formato, no fim do arquivo.
inline constexpr char kRecentBrushesChunkMagic[8] = {'D', 'R', 'A', 'W', 'R', 'B', 'R', '1'};
inline constexpr uint32_t kRecentChunkVersion = 1;
inline constexpr uint32_t kMaxRecentFiles = 10;
inline constexpr uint32_t kMaxRecentPathBytes = 1024;

struct RecentFilesData {
    std::vector<std::string> paths;   // UTF-8, o mais recente primeiro, sem repetição

    bool operator==(const RecentFilesData&) const = default;
};

class UserSettingsRecentIO {
public:
    // Nada é escrito com a lista vazia (arquivo idêntico ao de antes da F50).
    static void Write(std::ostream& out, const RecentFilesData& recent,
                      const char (&magic)[8] = kRecentChunkMagic);
    // Ausente, de outra versão, truncado ou com CRC errado devolve false sem tocar em `out`.
    static bool Read(const uint8_t* data, size_t size, RecentFilesData& out,
                     const char (&magic)[8] = kRecentChunkMagic);
    // Bytes do apêndice que começa em `data` (0 se não for um apêndice de recentes inteiro): o da
    // curva de pressão (F49) vem logo depois.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size,
                                           const char (&magic)[8] = kRecentChunkMagic) noexcept;
    // Tira vazios, longos demais e repetidos (fica o primeiro) e corta no teto. Idempotente.
    static void Sanitize(RecentFilesData& recent) noexcept;
    // Põe `path` no topo, sem repetir, e corta no teto. Vazio ou longo demais não entra.
    static void Add(RecentFilesData& recent, const std::string& path);
    static void Remove(RecentFilesData& recent, const std::string& path);
};

} // namespace Draw
