#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// Leitor zip mínimo para importação (.bundle do Krita): diretório central, métodos "stored" (0) e
// "deflate" (8), CRC-32 conferido. Recusa criptografia e zip64. Contrato em SPEC-006 §6.

inline constexpr std::size_t kZipMaxEntries = 10000;
inline constexpr std::size_t kZipMaxEntryBytes = std::size_t{64} * 1024u * 1024u;

struct ZipEntry {
    std::string name;             // caminho dentro do zip, com "/"
    uint16_t method = 0;
    uint32_t crc32 = 0;
    uint32_t compressed_size = 0;
    uint32_t uncompressed_size = 0;
    uint32_t local_header_offset = 0;
    bool encrypted = false;
};

class ZipArchive {
public:
    // Fica com os bytes; nada é extraído até Extract.
    bool Load(std::vector<uint8_t> bytes, std::string& error);

    [[nodiscard]] const std::vector<ZipEntry>& Entries() const noexcept { return entries_; }
    // Entrada pelo caminho exato; nullptr se não houver.
    [[nodiscard]] const ZipEntry* Find(const std::string& name) const noexcept;
    bool Extract(const ZipEntry& entry, std::vector<uint8_t>& out, std::string& error) const;

private:
    std::vector<uint8_t> bytes_;
    std::vector<ZipEntry> entries_;
};

} // namespace Draw
