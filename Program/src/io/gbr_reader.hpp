#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// Pontas do GIMP/Krita: `.gbr` (uma ponta) e `.gih` (pincel animado: várias pontas em sequência).
// Contrato em specs/06_KRITA_GIMP_BRUSH_FORMATS.md.

inline constexpr int kGbrMaxDimensionPx = 8192;
inline constexpr std::size_t kGbrMaxNameBytes = 256;
inline constexpr std::size_t kGbrMaxFileBytes = std::size_t{256} * 1024u * 1024u;
inline constexpr int kGbrMaxSpacingPercent = 1000;   // acima disso o Krita recusa o arquivo
inline constexpr int kGbrDefaultSpacingPercent = 25; // v1 não tem espaçamento: o padrão do GIMP
inline constexpr int kGbrGrayBytes = 1;
inline constexpr int kGbrRgbaBytes = 4;

struct GbrBrush {
    std::string name;             // UTF-8
    int width = 0;
    int height = 0;
    int bytes_per_pixel = kGbrGrayBytes;   // 1 = cobertura (255 = tinta total); 4 = RGBA
    std::vector<uint8_t> pixels;  // largura × altura × bytes_per_pixel
    int spacing_percent = kGbrDefaultSpacingPercent;
};

struct GbrReadResult {
    bool ok = false;
    std::string error;
    std::string pipe_name;        // só .gih: o nome da 1ª linha
    std::vector<GbrBrush> brushes;   // .gbr: 1; .gih: os quadros na ordem do arquivo
};

[[nodiscard]] GbrReadResult ReadGbr(const uint8_t* data, std::size_t size);
[[nodiscard]] GbrReadResult ReadGih(const uint8_t* data, std::size_t size);
// Lê o arquivo inteiro (até kGbrMaxFileBytes); devolve false com `error` preenchido.
[[nodiscard]] bool ReadBinaryFile(const std::string& path, std::size_t max_bytes,
                                  std::vector<uint8_t>& out, std::string& error);

} // namespace Draw
