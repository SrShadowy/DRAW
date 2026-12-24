#pragma once

#include "../brush/brush_preset.hpp"
#include "../core/effects/gradient_ramp.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// F21i — pacote de VÁRIOS pincéis (.drawbrushes): cabeçalho + um único fluxo zlib no nível máximo.
// Dentro do fluxo, cada pincel é um .drawbrush inteiro (tamanho + bytes), gravado com as máscaras
// SEM compressão: o fluxo de fora comprime metas, máscaras e o que se repete entre pincéis de uma vez.
//
// Layout (little-endian):
//   magic[16] "DRAW_BRUSHES_01" | u32 versão | u32 pincéis | u32 bytes descomprimidos | fluxo zlib
//   fluxo: { u32 tamanho | .drawbrush } × pincéis
//   depois do fluxo, se houver: os degradês da pessoa (F55, gradient_io.hpp); quem não conhece ignora
inline constexpr char kBrushPackMagic[16] = "DRAW_BRUSHES_01";
inline constexpr uint32_t kBrushPackVersion = 1;
inline constexpr int kBrushPackZlibLevel = 9;   // Z_BEST_COMPRESSION: o pacote é gravado raramente
inline constexpr uint32_t kBrushPackMaxBrushes = 1024;
inline constexpr std::size_t kBrushPackMaxRawBytes = 256u << 20;      // teto descomprimido (bomba zip)
inline constexpr std::size_t kBrushPackMaxFileBytes = 128u << 20;     // teto do arquivo lido

struct BrushPackReadResult {
    bool ok = false;
    std::vector<BrushPreset> presets;   // na ordem do pacote
    int skipped_invalid = 0;            // entradas que não abriram como .drawbrush
    std::vector<GradientPreset> gradients;   // F55
};

[[nodiscard]] bool BrushPackBytes(const std::vector<BrushPreset>& presets, std::vector<uint8_t>& out_bytes,
                                  const std::vector<GradientPreset>& gradients = {});
[[nodiscard]] bool SaveBrushPack(const std::string& file_path, const std::vector<BrushPreset>& presets,
                                 const std::vector<GradientPreset>& gradients = {});

// Cabeçalho ou fluxo inválido = ok false. Uma entrada ruim é pulada (skipped_invalid) e as outras abrem.
[[nodiscard]] BrushPackReadResult ParseBrushPackBytes(const uint8_t* data, std::size_t size);
[[nodiscard]] BrushPackReadResult LoadBrushPack(const std::string& file_path);

} // namespace Draw
