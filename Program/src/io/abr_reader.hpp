#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// Leitor de pincéis do Photoshop (.abr) — só as pontas amostradas. Contrato em
// specs/05_ABR_BRUSH_FORMAT.md (versões 1, 2, 6 e 10; computados e descritor `desc` fora).

inline constexpr int kAbrMaxTipDimensionPx = 8192;
inline constexpr std::size_t kAbrMaxFileBytes = std::size_t{256} * 1024u * 1024u;
inline constexpr std::size_t kAbrMaxTips = 4096;
// Espaçamento usado quando o arquivo não traz um (v6 guarda no `desc`, não lido): o padrão do Photoshop.
inline constexpr int kAbrDefaultSpacingPercent = 25;
inline constexpr int kAbrNoSpacing = -1;

struct AbrTip {
    std::string name;            // UTF-8; vazio quando o arquivo não traz nome (v1, v6, v10)
    int width = 0;
    int height = 0;
    std::vector<uint8_t> mask;   // largura × altura, 255 = tinta total (mesma semântica do BrushTip)
    int spacing_percent = kAbrNoSpacing;   // % do diâmetro; kAbrNoSpacing = não informado ou desligado
};

struct AbrReadResult {
    bool ok = false;             // true = ao menos uma ponta lida
    std::string error;           // primeiro problema encontrado (pode vir junto com ok, ex.: truncado)
    uint16_t version = 0;
    uint16_t subversion = 0;
    std::vector<AbrTip> tips;
    int skipped_computed = 0;    // pincéis paramétricos (tipo 1), sem amostra para importar
    int skipped_invalid = 0;     // amostras corrompidas ou fora dos limites
};

[[nodiscard]] AbrReadResult ReadAbr(const uint8_t* data, std::size_t size);
[[nodiscard]] AbrReadResult ReadAbrFile(const std::string& path);

} // namespace Draw
